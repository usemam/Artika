#include "command_dispatcher.h"

CommandDispatcher::CommandDispatcher(RadioInterface& radio, StateManager& state)
    : radio_(radio)
    , state_(state)
    , callback_(nullptr)
{
}

CommandResult CommandDispatcher::execute(const FanCommand& cmd, CommandSource source) {
    CommandResult result;
    result.success = false;

    if (!radio_.isInitialized()) {
        result.errorMessage = "Radio unavailable";
        result.newState = state_.getState();
        return result;
    }

    // Note: actual transmission is now handled by artikaCodes.send()
    // This dispatcher is kept for MQTT command routing compatibility
    state_.updateFromCommand(cmd, true);
    result.success = true;
    result.errorMessage = "";
    result.newState = state_.getState();

    if (callback_) {
        callback_(result.newState, source);
    }

    return result;
}

void CommandDispatcher::onStateChange(StateChangeCallback cb) {
    callback_ = cb;
}
