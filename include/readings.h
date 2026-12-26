#include <deque>
#include <vector>

struct RegisterReading{
  uint8_t registryID;
  std::vector<uint8_t> buffer_data;        // the raw reply, length = bytes.size()
};

struct ReadingSession {
  uint32_t ts;                    // epoch seconds (or uptime if there is no valid time yet)
  uint16_t cfgRev;                // configuration revision when it was read
  std::vector<RegisterReading> registers;
};
std::deque<ReadingSession> xReadings;

bool addSession(ReadingSession&& s) {
  if (ESP.getFreeHeap() > MIN_FREE_MEM){
    xReadings.push_back(std::move(s));
    return true;
  }
  bzqPrintf(LOG_INFO,"[addSession] avialable size of memory balow limit (%ld). New reaging not stored in RAM!\n", MIN_FREE_MEM);
  return false;
}




