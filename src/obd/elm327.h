#pragma once

#include <Arduino.h>

// Minimal ELM327 command client over any Arduino Stream (WiFi TCP or Bluetooth serial).
// Commands are blocking, so call it from its own FreeRTOS task, never from the UI loop.
class Elm327 {
   public:
    void attach(Stream &stream) { stream_ = &stream; }

    // Sends `command` and waits for the ELM327 ">" prompt.
    // Fills `response` with the reply (spaces removed, lines separated by '\n').
    // Returns false on timeout.
    bool command(const char *command, char *response, size_t responseSize, uint32_t timeoutMs);

    // Setup: no echo/spaces/headers, normal adaptive timing, auto protocol.
    // Returns false if the adapter doesn't answer.
    bool setup();

    // Asks the car for its supported PIDs. Needs the ignition on; on older cars the first try
    // runs the slow K-line start-up (a few seconds).
    enum class CarStatus { Answering, NotAnswering, AdapterSilent };
    CarStatus detectCar();

    // The raw reply to the last detectCar() request, for the serial log.
    const char *lastReply() const { return lastReply_; }

    // "ATSP<protocol>": '0' = automatic, '3' = ISO 9141-2, '4' = KWP2000 slow init, '5' = KWP2000 fast init.
    bool setProtocol(char protocol);

   private:
    Stream *stream_ = nullptr;
    char lastReply_[96] = "";
};

// Helpers for parsing ELM327 replies.
namespace elm {

// Finds the reply to a Mode 01 request for `pid` (e.g. "410C1AF8") and copies up to `maxBytes`
// data bytes into `out`. Returns the number of bytes found, or 0 if the reply isn't there.
int parseMode01(const char *response, uint8_t pid, uint8_t *out, int maxBytes);

// True for replies that mean "this car doesn't support that request".
bool isNoData(const char *response);

// Decodes the first stored trouble code in a Mode 03 reply into e.g. "P0301". Returns false if none.
bool parseFirstTroubleCode(const char *response, char *out, size_t outSize);

}  // namespace elm
