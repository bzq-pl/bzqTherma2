#include <HardwareSerial.h>

HardwareSerial hpSerial(1);
#define SERIAL_CONFIG (SERIAL_8E1)
#define SERIAL_FLUSH_TX_ONLY false

#define SER_TIMEOUT 500000 //leave 300ms for the machine to answer

SemaphoreHandle_t hpSerialMutex = xSemaphoreCreateRecursiveMutex();
void hpSerialLock() { xSemaphoreTakeRecursive(hpSerialMutex, portMAX_DELAY); }
void hpSerialUnlock() { xSemaphoreGiveRecursive(hpSerialMutex); }

unsigned char getCRC(unsigned char *src, int len)
{
  unsigned char b = 0;
  for (int i = 0; i < len; i++)
  {
    b += src[i];
  }
  return ~b;
}

void logBuffer(unsigned char *buffer, size_t len)
{
  char bufflog[250] = {0};
  for (size_t i = 0; i < len; i++)
  {
    sprintf(bufflog + i * 5, "0x%02x ", buffer[i]);
  }
  // mqttSerial.print(bufflog);
  // Serial.printf("[logBuffer] bufflog:%s\n", bufflog);
}

int get_reply_len(char regID, char protocol='I')
{
  if (protocol == 'I')
  {
    // Backward compatible behavior. Actual length is dynamic and returned
    // on 3rd byte of the response.
    return 12;
  }
  else
  {
    // Protocol S has hard-coded values based on the requested registry
    switch (regID)
    {
      case 0x50:
        return 6;
      case 0x56:
        return 4;
      default:
        return 18;
    }
  }
}

int queryRegistryUnLocked(char regID, unsigned char *buffer, char protocol='I');

int queryRegistry(char regID, unsigned char *buffer, char protocol='I'){
  hpSerialLock();
  int x_len = queryRegistryUnLocked(regID, buffer, protocol);
  hpSerialUnlock();
  return x_len;
}

int queryRegistryUnLocked(char regID, unsigned char *buffer, char protocol)
{

  // Serial.printf("QueringRegister: %s\n", buffer);

  //preparing command:
  unsigned char prep[] = {0x03, 0x40, regID, 0x00};
  prep[3] = getCRC(prep, 3);
  int queryLength = 4;

  if (protocol == 'S')
  {
    prep[0] = 0x02;
    prep[1] = regID;
    prep[2] = getCRC(prep, 2);
    prep[3] = 0;
    queryLength = 3;
  }
  // bzqPrintf(LOG_INFO,"[queryRegistryUnLocked]:Querying register 0x%02x... ", regID);
  //Sending command to serial
  hpSerial.flush(SERIAL_FLUSH_TX_ONLY); //Prevent possible pending info on the read
  hpSerial.write((uint8_t*) prep, queryLength);
  int64_t start = /*millis()*/(esp_timer_get_time());

  int len = 0;
  int replyLen = get_reply_len(regID, protocol);

  while ((len < replyLen) && (/*millis()*/(esp_timer_get_time()) < (start + SER_TIMEOUT)))
  {
    if (hpSerial.available())
    {
      // Serial.printf("index: %d ", len);
      buffer[len++] = hpSerial.read();
      // Serial.printf("buffer[index]: 0x%02x\n", buffer[len-1]);
      if (protocol == 'I' && len == 3)
      {
        // Override reply length with the actual one (not counting already read bytes, see doc/Daikin I protocol.md)
        replyLen = buffer[2] + 2;
      }
      // Error reply common to both protocols
      if (len == 2 && buffer[0] == 0x15 && buffer[1] == 0xea)
      {
        // HP didn't understand the command
        bzqPrintf(LOG_INFO,"Error 0x15 0xEA returned from HP\n");
        delay(500);
        return -1;
      }
    }
  }
  if (/*millis()*/(esp_timer_get_time()) >= (start + SER_TIMEOUT))
  {
    if (len == 0)
    {
      bzqPrintf(LOG_INFO,"Time out! Check connection\n");
    }
    else
    {
      bzqPrintf(LOG_INFO,"ERR: Time out on register 0x%02x! got %d/%d bytes\n", regID, len, replyLen);
      logBuffer(buffer, len);
    }
    //delay(500);
    return -1;
  }
  logBuffer(buffer, len);
  if (getCRC(buffer, len - 1) != buffer[len - 1])
  {
    bzqPrintf(LOG_INFO,"ERROR: Wrong CRC on register 0x%02x. Calculated 0x%2x but got 0x%2x\nBuffer: ",regID, getCRC(buffer, len - 1), buffer[len - 1]);
    logBuffer(buffer,len);
    return -1;
  }
  else
  {
    bzqPrintf(LOG_INFO, ".. CRC OK!\n");
    return len;
  }
}
