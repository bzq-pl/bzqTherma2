enum StoredResult { STORED_OK, STORED_END, STORED_BAD, STORED_SD_ERROR };


bool mountSD() {
  SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
  if (!SD.begin(SD_SPI_CS_PIN, SPI, 25000000, "/sd", 1)) {
    Serial.printf("[mountSD] SD mount failed\n");
    M5.Display.printf("SD mount failed\n");
    return false;
  }
  Serial.println("tu2");
  if (SD.cardType() == CARD_NONE) {
    Serial.printf("[mountSD] No SD card\n");
    M5.Display.printf("No SD card\n");
    return false;
  }
  Serial.printf("[mountSD] Card size: %d MB\n", (uint32_t)(SD.cardSize() / 1024 / 1024));
  return true;
}

// bool aliveSD() {
//   static uint8_t sector[512];
//   return SD.readRAW(sector, 0);   // real read of the first sector
// }
bool aliveSD() {
  static uint8_t sector[512];
  if (SD.cardType() == CARD_NONE)  // not mounted: readRAW() would crash
    return false;
  return SD.readRAW(sector, 0);
}

bool ensureSD() {
  if (aliveSD())
    return true;
  SD.end();                       // drop the stale mount
  if (mountSD()) return true;        // try again
  else return false;
}

static bool writeBytes(File &f, const void *data, size_t len) {
  return len == 0 || f.write(static_cast<const uint8_t *>(data), len) == len;
}

template <typename T>
static bool writeValue(File &f, T value) {
  return writeBytes(f, &value, sizeof(value));
}

// File layout (little-endian):
// "RDNG" | u8 version | u32 sessionCount
//   session:  u32 ts | u16 cfgRev | u16 registerCount
//   register: u8 registryID | u16 length | data[length]
//
// usage:
//   if (ensureSD() && !saveReadings(xReadings, "/readings.txt")) {
//     Serial.println("Saving readings failed");
//   }
//
// IMPORTANT:
//    Pleae remove ReadingSession records from memory when they correctly saved in file
bool saveReadings(const std::deque<ReadingSession> &readings, const char *path) {
  String tmpPath = String(path) + ".tmp";
  bool ok = false;
  size_t expected = 0;

  File f = SD.open(tmpPath.c_str(), FILE_WRITE);
  if (!f)
    return false;
  if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) {  // mutex block section
    expected = 4 + 1 + 4;   // header size
    ok = writeBytes(f, "RDNG", 4)
          && writeValue<uint8_t>(f, 1)
          && writeValue<uint32_t>(f, readings.size());

    for (const auto &s : readings) {
      if (!ok) break;
      ok = s.registers.size() <= UINT16_MAX
        && writeValue<uint32_t>(f, s.ts)
        && writeValue<uint16_t>(f, s.cfgRev)
        && writeValue<uint16_t>(f, s.registers.size());
      expected += 8;

      for (const auto &r : s.registers) {
        if (!ok) break;
        ok = r.buffer_data.size() <= UINT16_MAX
          && writeValue<uint8_t>(f, r.registryID)
          && writeValue<uint16_t>(f, r.buffer_data.size())
          && writeBytes(f, r.buffer_data.data(), r.buffer_data.size());
        expected += 3 + r.buffer_data.size();
      }
    }
    xSemaphoreGive(xMutex);            // mutex release section
  }
  f.close();

  // close() reports no errors, so check the size on the card
  if (ok) {
    File check = SD.open(tmpPath.c_str(), FILE_READ);
    ok = check && check.size() == expected;
    if (check)
      check.close();
  }

  if (!ok) {
    SD.remove(tmpPath.c_str());
    return false;
  }

  SD.remove(path);               // rename fails if the target exists
  return SD.rename(tmpPath.c_str(), path);
}

static bool readBytes(File &f, void *data, size_t len) {
  return len == 0 || f.read(static_cast<uint8_t *>(data), len) == len;
}

template <typename T>
static bool readValue(File &f, T &value) {       // & : fills the caller's variable
  return readBytes(f, &value, sizeof(value));
}


// usage:
//   if (sdReady && loadReadings(xReadings, "/readings.txt")) {
//     Serial.printf("Loaded %u sessions\n", (unsigned)xReadings.size());
//   }
bool loadReadings(std::deque<ReadingSession> &readings, const char *path) {
  // recover if power was lost between remove() and rename() while saving
  String tmpPath = String(path) + ".tmp";
  if (!SD.exists(path) && SD.exists(tmpPath.c_str())) {
    SD.rename(tmpPath.c_str(), path);
  }

  File f = SD.open(path, FILE_READ);
  if (!f)
    return false;

  char magic[4];
  uint8_t version = 0;
  uint32_t sessionCount = 0;
  bool ok = readBytes(f, magic, 4) && memcmp(magic, "RDNG", 4) == 0
         && readValue(f, version) && version == 1
         && readValue(f, sessionCount);

  std::deque<ReadingSession> loaded;

  for (uint32_t i = 0; ok && i < sessionCount; i++) {
    ReadingSession s;
    uint16_t regCount = 0;
    ok = readValue(f, s.ts)
      && readValue(f, s.cfgRev)
      && readValue(f, regCount);

    for (uint16_t j = 0; ok && j < regCount; j++) {
      RegisterReading r;
      uint16_t len = 0;
      ok = readValue(f, r.registryID)
        && readValue(f, len)
        && len <= f.size() - f.position();   // reject impossible lengths
      if (!ok)
        break;

      r.buffer_data.resize(len);             // make room before reading
      ok = readBytes(f, r.buffer_data.data(), len);
      if (ok)
        s.registers.push_back(std::move(r));
    }

    if (ok)
      loaded.push_back(std::move(s));
  }

  ok = ok && f.position() == f.size();       // no unexpected extra bytes
  f.close();

  if (ok)
    for (auto &s : loaded)
      readings.push_back(std::move(s));
  return ok;
}

/*
// first /rd_*.txt in the root folder, "" if there is none. Call with the SD lock held.
static String findStoredFile() {
  String found;
  File dir = SD.open("/");
  if (!dir)
    return found;
  // mountSD() allows only 1 open file: close each entry before opening the next one
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String name = f.name();
    bool match = !f.isDirectory() && name.startsWith("rd_") && name.endsWith(".txt");
    f.close();
    if (match) {
      found = "/" + name;
      break;
    }
  }
  dir.close();
  return found;
}

// Reads the session at 'offset' (0 = first one) and moves 'offset' to the next one.
// Call with the SD lock held.
static StoredResult readStoredSession(const char *path, size_t &offset, ReadingSession &s) {
  File f = SD.open(path, FILE_READ);
  if (!f)
    return STORED_SD_ERROR;

  StoredResult result = STORED_BAD;
  bool ok = true;

  if (offset == 0) {
    char magic[4];
    uint8_t version = 0;
    uint32_t sessionCount = 0;
    ok = readBytes(f, magic, 4) && memcmp(magic, "RDNG", 4) == 0
      && readValue(f, version) && version == 1
      && readValue(f, sessionCount);
    if (ok)
      offset = RD_HEADER_SIZE;
  }

  if (ok && offset == f.size()) {
    result = STORED_END;
  } else if (ok && f.seek(offset)) {
    uint16_t regCount = 0;
    ok = readValue(f, s.ts) && readValue(f, s.cfgRev) && readValue(f, regCount);

    for (uint16_t j = 0; ok && j < regCount; j++) {
      RegisterReading r;
      uint16_t len = 0;
      ok = readValue(f, r.registryID) && readValue(f, len) && len <= f.size() - f.position();
      if (!ok)
        break;
      r.buffer_data.resize(len);
      ok = readBytes(f, r.buffer_data.data(), len);
      if (ok)
        s.registers.push_back(std::move(r));
    }

    if (ok) {
      offset = f.position();
      result = STORED_OK;
    }
  }

  f.close();
  return result;
}

// Sends up to maxSessions stored sessions. Returns how many were sent.
// A file is deleted only after all its sessions were published.
// The SD lock is NOT held while publishing, so hpLoop can still save.
int sendStoredReadings(int maxSessions) {
  static String path;        // file being sent; kept between calls
  static size_t offset = 0;  // position of the next unsent session
  int sent = 0;

  while (sent < maxSessions && mqttIsConnected()) {
    ReadingSession s;

    if (!sdLock())
      break;
    if (!ensureSD()) {
      sdUnlock();
      break;
    }
    if (path.length() == 0 || !SD.exists(path.c_str())) {
      path = findStoredFile();
      offset = 0;
    }
    if (path.length() == 0) {  // nothing left to send
      sdUnlock();
      break;
    }

    size_t next = offset;
    StoredResult result = readStoredSession(path.c_str(), next, s);

    if (result == STORED_END) {
      bool removed = SD.remove(path.c_str());
      sdUnlock();
      bzqPrintf(LOG_INFO, "[sendStoredReadings] %s sent, removed: %d\n", path.c_str(), removed);
      if (!removed)
        break;
      path = "";
      continue;
    }
    if (result == STORED_BAD) {  // keep it for inspection, but don't let it block the others
      String badPath = path + ".bad";
      bool renamed = SD.rename(path.c_str(), badPath.c_str());
      sdUnlock();
      bzqPrintf(LOG_INFO, "[sendStoredReadings] %s is damaged, renamed: %d\n", path.c_str(), renamed);
      if (!renamed)
        break;
      path = "";
      continue;
    }
    sdUnlock();

    if (result != STORED_OK || !publishSession(s))
      break;                   // try the same session again in the next cycle

    offset = next;
    sent++;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return sent;
}
 */

 // Writes 'batch' as /rd_<ts>.txt files and removes what was saved from it.
// On failure the unsaved sessions stay in 'batch'. Call with the SD lock held.
bool saveInChunks(std::deque<ReadingSession> &batch) {
  while (!batch.empty()) {
    size_t n = std::min(batch.size(), MAX_SESSIONS_PER_FILE);
    std::deque<ReadingSession> chunk(std::make_move_iterator(batch.begin()),
                                     std::make_move_iterator(batch.begin() + n));
    char path[32];
    time_t t = batch.front().ts;          // gmtime_r needs a time_t*, ts is uint32_t
    struct tm tmUtc;
    gmtime_r(&t, &tmUtc);
    strftime(path, sizeof(path), "/rd_%Y%m%d%H%M%S.txt", &tmUtc);    
    // snprintf(path, sizeof(path), "/rd_%lu.txt", (unsigned long)chunk.front().ts);
    if (!saveReadings(chunk, path)) {
      std::move(chunk.begin(), chunk.end(), batch.begin());   // give them back
      return false;
    }
    batch.erase(batch.begin(), batch.begin() + n);
  }
  return true;
}

// first /rd_*.txt in the root folder, "" if there is none. Call with the SD lock held.
static String findStoredFile() {
  String found;
  File dir = SD.open("/");
  if (!dir)
    return found;
  // mountSD() allows only 1 open file: close each entry before opening the next one
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String name = f.name();
    bool match = !f.isDirectory() && name.startsWith("rd_") &&
                 (name.endsWith(".txt") || name.endsWith(".txt.tmp"));
    f.close();
    if (match) {
      found = "/" + name;
      break;
    }
  }
  dir.close();
  if (found.endsWith(".tmp")) {   // interrupted save
    String fixed = found.substring(0, found.length() - 4);
    if (!SD.rename(found.c_str(), fixed.c_str()))
      return "";
    found = fixed;
  }
  return found;
}

// Sends the sessions of one file. Returns how many were published.
// The file is deleted only if all of them were; otherwise it is sent again later.
// The SD lock is NOT held while publishing, so hpLoop can still save.
int sendStoredFile() {
  if (!mqttIsConnected() || !sdLock())
    return 0;

  std::deque<ReadingSession> sessions;
  String path;
  if (ensureSD())
    path = findStoredFile();
  if (path.length() && !loadReadings(sessions, path.c_str())) {
    // damaged: keep it for inspection, but don't let it block the others
    bool renamed = SD.rename(path.c_str(), (path + ".bad").c_str());
    bzqPrintf(LOG_INFO, "[sendStoredFile] %s is damaged, renamed: %d\n", path.c_str(), renamed);
    path = "";
  }
  sdUnlock();
  if (path.length() == 0)
    return 0;

  int sent = 0;
  for (const auto &s : sessions) {
    if (!publishSession(s))
      return sent;
    sent++;
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  if (sdLock()) {
    bool removed = SD.remove(path.c_str());
    sdUnlock();
    bzqPrintf(LOG_INFO, "[sendStoredFile] %s sent, removed: %d\n", path.c_str(), removed);
  }
  return sent;
}