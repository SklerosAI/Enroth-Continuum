#include "GUIMessageQueue.h"

#include <queue>

#include "Library/Diagnostics/RollingDiagnosticWriter.h"

void GUIFrameMessageQueue::clear() {
    if (!messageQueue.empty())
        recordDiagnosticGuiMessage("clear", static_cast<int>(UIMSG_Invalid), static_cast<int>(messageQueue.size()), 0);
    std::queue<GUIMessage> empty;

    messageQueue.swap(empty);
}

void GUIFrameMessageQueue::popMessage(UIMessageType *msg, int *param, int *param2) {
    peekMessage(msg, param, param2);
    if (!messageQueue.empty()) {
        const GUIMessage &message = messageQueue.front();
        recordDiagnosticGuiMessage("pop", static_cast<int>(message.type), message.param, message.param2);
        messageQueue.pop();
    }
}

void GUIFrameMessageQueue::peekMessage(UIMessageType *msg, int *param, int *param2) {
    assert(msg != nullptr);

    *msg = UIMSG_Invalid;
    if (param) {
        *param = 0;
    }
    if (param2) {
        *param2 = 0;
    }

    if (messageQueue.empty()) {
        return;
    }

    const GUIMessage &message = messageQueue.front();

    *msg = message.type;
    if (param) {
        *param = message.param;
    }
    if (param2) {
        *param2 = message.param2;
    }
}

void GUIFrameMessageQueue::addGUIMessage(UIMessageType msg, int param, int param2) {
    GUIMessage message;
    message.type = msg;
    message.param = param;
    message.param2 = param2;
    messageQueue.push(message);
    recordDiagnosticGuiMessage("enqueue", static_cast<int>(msg), param, param2);
}
