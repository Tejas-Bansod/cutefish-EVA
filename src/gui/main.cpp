// SPDX-FileCopyrightText: 2026 Cutefish OS Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include "base/event_loop.h"
#include "core/agent_session.h"
#include "core/llm_client.h"
#include "core/os_tools.h"
#include "core/tool_registry.h"
#include "cutefish/aistudio/aistudio.h"
#include "ui/application.h"
#include "ui/button.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "ui/window.h"

#include <memory>
#include <string>
#include <thread>

using namespace cutefish::ui;

namespace {

class EvaView : public Column
{
public:
    explicit EvaView(cutefish::base::EventLoop& loop)
        : m_loopHandle(loop.handle())
        , m_aiClient(cutefish::base::dbus::Connection::session(&loop))
    {
        cutefish::eva::registerBuiltinOsTools(m_tools);
        m_session = std::make_unique<cutefish::eva::AgentSession>(
            m_tools,
            [this](const auto& msgs, const auto& onDelta) {
                std::string model = m_aiClient.isLoaded() ? m_aiClient.activeModel() : "mock-cutefish-local";
                cutefish::eva::HttpLlmClient client("127.0.0.1", 11434, model);
                return client.complete(msgs, onDelta);
            });

        setMargins({20, 20, 20, 20});
        setSpacing(12);

        auto* title = addChild<Label>("Cutefish EVA");
        title->setFontSize(22);
        title->setWeight(600);

        m_output = addChild<Label>("Ask EVA to inspect files, check system info, or run tasks.");
        m_output->setWrap(true);
        m_output->setLayoutHints({.fillWidth = true, .fillHeight = true});

        auto* row = addChild<Row>();
        row->setSpacing(10);
        row->setLayoutHints({.fillWidth = true});

        m_input = row->addChild<TextField>();
        m_input->setPlaceholder("Ask EVA...");
        m_input->setLayoutHints({.fillWidth = true});

        auto* send = row->addChild<Button>("Ask");
        send->onClicked = [this] { submit(); };
    }

private:
    void submit()
    {
        std::string prompt = m_input->text();
        if (prompt.empty())
            return;
        m_input->setText({});
        m_output->setText("Thinking...");

        std::thread([this, prompt = std::move(prompt)]() {
            cutefish::eva::AgentCallbacks cb;
            std::string reply = m_session->runTurn(prompt, cb);
            m_loopHandle.post([this, reply = std::move(reply)]() {
                m_output->setText(reply);
            });
        }).detach();
    }

    cutefish::base::LoopHandle m_loopHandle;
    cutefish::aistudio::AIStudioClient m_aiClient;
    cutefish::eva::ToolRegistry m_tools;
    std::unique_ptr<cutefish::eva::AgentSession> m_session;
    Label* m_output = nullptr;
    TextField* m_input = nullptr;
};

} // namespace

int main(int argc, char** argv)
{
    Application app(argc, argv);
    auto window = std::make_unique<Window>(SizeF{560, 440});
    window->setTitle("Cutefish EVA");
    window->setRootView(std::make_unique<EvaView>(app.eventLoop()));
    window->show();
    return app.exec();
}
