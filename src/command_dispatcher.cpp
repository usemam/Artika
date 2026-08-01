#include "command_dispatcher.h"

CommandDispatcher::CommandDispatcher(RadioInterface& radio, PayloadCodec& codec, StateManager& state)
    : radio_(radio)
    , codec_(codec)
    , state_(state)
    , callback_(nullptr)
    , maxRetries_(3)
    , ackTimeoutMs_(10)
{
}

CommandResult CommandDispatcher::execute(const FanCommand& cmd, CommandSource source) {
    CommandResult result;
    result.success = false;

    // Step 1: Check radio availability FIRST
    if (!radio_.isInitialized()) {
        result.errorMessage = "Radio unavailable: RF transceiver not initialized";
        result.newState = state_.getState();
        return result;
    }

    // Step 2: Validate and format command via PayloadCodec
    FormatResult formatResult = codec_.format(cmd);
    if (!formatResult.success) {
        result.errorMessage = formatResult.errorMessage;
        result.newState = state_.getState();
        return result;
    }

    // Step 3: Transmit with retries
    // First attempt + up to maxRetries_ re-transmits = maxRetries_+1 total attempts
    TransmitResult txResult;
    uint8_t attempts = 0;
    bool transmitted = false;

    for (uint8_t i = 0; i <= maxRetries_; i++) {
        txResult = radio_.transmit(formatResult.payload, formatResult.length);
        attempts = i + 1;

        if (txResult.success) {
            transmitted = true;
            break;
        }

        // Only retry on no_ack; abort on other errors (e.g., spi_error)
        if (txResult.errorReason != "no_ack") {
            break;
        }
    }

    if (!transmitted) {
        // All attempts failed
        result.success = false;
        String attemptsStr;
        attemptsStr += (char)('0' + attempts);
        result.errorMessage = "Transmission failed after " + attemptsStr +
            " attempt(s): " + txResult.errorReason;
        result.newState = state_.getState();
        return result;
    }

    // Step 4: Success — update state optimistically
    state_.updateFromCommand(cmd, true);
    result.success = true;
    result.errorMessage = "";
    result.newState = state_.getState();

    // Step 5: Invoke state change callback if registered
    if (callback_) {
        callback_(result.newState, source);
    }

    return result;
}

void CommandDispatcher::onStateChange(StateChangeCallback cb) {
    callback_ = cb;
}
