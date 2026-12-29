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

bool aliveSD() {
  static uint8_t sector[512];
  return SD.readRAW(sector, 0);   // real read of the first sector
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
//   if (ensureSD() && !saveReadings(xReadings, "/readings.bin")) {
//     Serial.println("Saving readings failed");
//   }
//
// IMPORTANT:
//    Pleae remove ReadingSession records from memory when they correctly saved in file
bool saveReadings(const std::deque<ReadingSession> &readings, const char *path) {
  String tmpPath = String(path) + ".tmp";
  bool ok;
  size_t expected;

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
//   if (sdReady && loadReadings(xReadings, "/readings.bin")) {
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
    if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) {  // mutex block section
      for (auto &s : loaded)
        readings.push_back(std::move(s));
      xSemaphoreGive(xMutex);            // mutex release section
    }
  return ok;
}