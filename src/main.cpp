// masu AutoDecor AI — independently authored Geode v6 proof of concept.
// Scope: select editor objects, request a plan from the user-selected API,
// validate a strict decorative object allowlist, and place additions.
// This version has not yet been compiled or device-tested.

#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <cmath>
#include <chrono>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    struct Decoration {
        int id = 503;
        float dx = 0.f;
        float dy = 0.f;
        float scale = 1.f;
        float rotation = 0.f;
    };

    bool isSafeDecoration(int id) {
        // Curated from Geometry Dash object IDs: glow, pulse, chains,
        // and decorative geometric segments. Never trust IDs from the AI.
        switch (id) {
            case 495: case 496: case 497: case 498: case 499:
            case 500: case 501: case 502: case 503: case 504: case 505:
                return true;
            default: return false;
        }
    }

    float clampf(float n, float low, float high) {
        return std::max(low, std::min(high, n));
    }

    bool validModel(std::string const& model) {
        if (model.empty() || model.size() > 128) return false;
        for (unsigned char c : model) {
            if (!(std::isalnum(c) || c == '/' || c == '-' ||
                  c == '_' || c == '.' || c == ':')) return false;
        }
        return true;
    }

    bool validCustomURL(std::string const& url) {
        // API credentials must only be sent to an HTTPS endpoint.
        if (url.size() < 12 || url.size() > 512 || url.rfind("https://", 0) != 0) return false;
        for (unsigned char c : url) {
            if (std::isspace(c) || c < 32 || c == '#' || c == '@' || c == '\\') return false;
        }
        return true;
    }

    matjson::Value asArrayValue(std::initializer_list<matjson::Value> values) {
        return matjson::Value(std::vector<matjson::Value>(values));
    }

    // All providers must produce the same restrictive decoration-plan JSON.
    std::vector<Decoration> parseDecorationText(std::string text, int limit) {
        std::vector<Decoration> out;
        // Accept the occasional fenced response when a model ignores JSON-only instructions.
        if (auto fence = text.find("```"); fence != std::string::npos) {
            auto openEnd = text.find('\n', fence);
            auto close = text.find("```", openEnd == std::string::npos ? fence + 3 : openEnd + 1);
            if (openEnd != std::string::npos && close != std::string::npos) {
                text = text.substr(openEnd + 1, close - openEnd - 1);
            }
        }
        auto planResult = matjson::parse(text);
        if (planResult.isErr()) return out;
        auto objectsResult = planResult.unwrap()["objects"].asArray();
        if (objectsResult.isErr()) return out;
        auto const& objects = objectsResult.unwrap();
        for (auto const& object : objects) {
            if (static_cast<int>(out.size()) >= limit) break;
            if (!object.isObject()) continue;
            int id = static_cast<int>(object["id"].asInt().unwrapOr(0));
            if (!isSafeDecoration(id)) continue;
            auto valueNum = [](matjson::Value const& val, double fallback) -> double {
                auto d = val.asDouble();
                if (d.isOk()) return d.unwrap();
                auto i = val.asInt();
                return i.isOk() ? static_cast<double>(i.unwrap()) : fallback;
            };
            double dx = valueNum(object["dx"], 0.0);
            double dy = valueNum(object["dy"], 0.0);
            double scale = valueNum(object["scale"], 1.0);
            double rotation = valueNum(object["rotation"], 0.0);
            if (!std::isfinite(dx) || !std::isfinite(dy) ||
                !std::isfinite(scale) || !std::isfinite(rotation)) continue;
            out.push_back({id,
                           clampf(static_cast<float>(dx), -240.f, 240.f),
                           clampf(static_cast<float>(dy), -180.f, 180.f),
                           clampf(static_cast<float>(scale), 0.3f, 2.f),
                           clampf(static_cast<float>(rotation), -360.f, 360.f)});
        }
        return out;
    }

    // Get the model's text from a supported provider's envelope.
    std::string extractAIText(matjson::Value const& response, std::string const& provider) {
        if (provider == "Gemini") {
            auto candidatesResult = response["candidates"].asArray();
            if (candidatesResult.isErr()) return "";
            auto const& candidates = candidatesResult.unwrap();
            if (candidates.empty()) return "";
            auto partsResult = candidates.front()["content"]["parts"].asArray();
            if (partsResult.isErr()) return "";
            auto const& parts = partsResult.unwrap();
            if (parts.empty()) return "";
            return parts.front()["text"].asString().unwrapOr("");
        }
        if (provider == "Claude") {
            auto contentResult = response["content"].asArray();
            if (contentResult.isErr()) return "";
            for (auto const& block : contentResult.unwrap()) {
                if (block["type"].asString().unwrapOr("") == "text") {
                    return block["text"].asString().unwrapOr("");
                }
            }
            return "";
        }
        // OpenAI / OpenAI-compatible chat completions.
        auto choicesResult = response["choices"].asArray();
        if (choicesResult.isErr()) return "";
        auto const& choices = choicesResult.unwrap();
        if (choices.empty()) return "";
        return choices.front()["message"]["content"].asString().unwrapOr("");
    }

    std::string endpointFor(std::string const& provider) {
        if (provider == "OpenAI") return "https://api.openai.com/v1/chat/completions";
        if (provider == "Groq") return "https://api.groq.com/openai/v1/chat/completions";
        if (provider == "OpenRouter") return "https://openrouter.ai/api/v1/chat/completions";
        if (provider == "DeepSeek") return "https://api.deepseek.com/chat/completions";
        if (provider == "Claude") return "https://api.anthropic.com/v1/messages";
        return "";
    }

}

class DecorPopup : public FLAlertLayer {
protected:
    EditorUI* m_ui = nullptr;
    TextInput* m_textInput = nullptr;
    CCLabelBMFont* m_status = nullptr;
    async::TaskHolder<web::WebResponse> m_request;
    bool m_busy = false;
    CCPoint m_anchor = cocos2d::CCPoint{0.f, 0.f};

    bool init(EditorUI* editorUI) {
        if (!FLAlertLayer::init(75)) return false;
        m_ui = editorUI;

        auto size = CCDirector::sharedDirector()->getWinSize();
        auto center = CCPoint{size.width / 2.f, size.height / 2.f};

        auto background = cocos2d::extension::CCScale9Sprite::create("GJ_square01.png");
        background->setContentSize({365.f, 235.f});
        background->setPosition(center);
        addChild(background);

        auto title = CCLabelBMFont::create("masu AutoDecor AI", "goldFont.fnt");
        title->setScale(0.7f);
        title->setPosition({center.x, center.y + 91.f});
        addChild(title);

        auto instruction = CCLabelBMFont::create("Select objects, then describe decoration", "chatFont.fnt");
        instruction->setScale(0.65f);
        instruction->setPosition({center.x, center.y + 49.f});
        addChild(instruction);

        m_textInput = TextInput::create(300.f, "e.g. glowing cyberpunk decoration", "chatFont.fnt");
        m_textInput->setPosition({center.x, center.y + 13.f});
        m_textInput->setString("neon glow with decorative particles");
        addChild(m_textInput);

        m_status = CCLabelBMFont::create("masuAI: set provider / model / key in settings", "chatFont.fnt");
        m_status->setScale(0.53f);
        m_status->setPosition({center.x, center.y - 29.f});
        addChild(m_status);

        auto buttons = CCMenu::create();
        buttons->setPosition(center);
        addChild(buttons);

        auto generateSprite = ButtonSprite::create("Generate", "goldFont.fnt", "GJ_button_01.png");
        generateSprite->setScale(0.85f);
        auto generate = CCMenuItemSpriteExtra::create(generateSprite, this,
                                                       menu_selector(DecorPopup::onGenerate));
        generate->setPosition({75.f, -77.f});
        buttons->addChild(generate);

        auto closeSprite = ButtonSprite::create("Close", "goldFont.fnt", "GJ_button_06.png");
        closeSprite->setScale(0.75f);
        auto closeButton = CCMenuItemSpriteExtra::create(closeSprite, this,
                                                         menu_selector(DecorPopup::onClosePressed));
        closeButton->setPosition({-88.f, -77.f});
        buttons->addChild(closeButton);

        setKeypadEnabled(true);
        setTouchEnabled(true);
        return true;
    }

    void status(char const* text) {
        if (m_status) m_status->setString(text);
    }

    void onClosePressed(CCObject*) {
        if (m_busy) {
            status("Generating... or wait for timeout");
            return;
        }
        setTouchEnabled(false);
        removeFromParentAndCleanup(true);
    }

    void onGenerate(CCObject*) {
        if (m_busy) return;
        if (!m_ui || !m_ui->m_editorLayer) {
            status("Editor unavailable");
            return;
        }
        std::string provider = Mod::get()->getSettingValue<std::string>("ai-provider");
        std::string key = Mod::get()->getSettingValue<std::string>("ai-key");
        std::string model = Mod::get()->getSettingValue<std::string>("ai-model");
        if (key.empty()) {
            status("Set your own API key in masuAI settings");
            return;
        }
        if (!validModel(model)) {
            status("Set a valid model ID in masuAI settings");
            return;
        }
        std::string userPrompt = m_textInput->getString();
        if (userPrompt.empty()) {
            status("Enter a decoration request");
            return;
        }
        if (userPrompt.size() > 350) userPrompt.resize(350);

        // Take a small snapshot of the selected objects. Never upload level
        // titles, credentials, player names, or whole level save data.
        std::vector<GameObject*> selection;
        if (m_ui->m_selectedObjects) {
            for (auto* item : CCArrayExt<CCObject*>(m_ui->m_selectedObjects)) {
                if (auto* obj = typeinfo_cast<GameObject*>(item)) selection.push_back(obj);
                if (selection.size() >= 32) break;
            }
        }
        if (selection.empty() && m_ui->m_selectedObject) {
            selection.push_back(m_ui->m_selectedObject);
        }
        if (selection.empty()) {
            status("Select at least one level object");
            return;
        }
        double sumX = 0, sumY = 0;
        for (auto* obj : selection) {
            sumX += obj->getPositionX();
            sumY += obj->getPositionY();
        }
        m_anchor = cocos2d::CCPoint{static_cast<float>(sumX / selection.size()),
                                    static_cast<float>(sumY / selection.size())};

        int limit = std::clamp(Mod::get()->getSettingValue<int>("max-deco"), 1, 100);
        std::string objectInfo;
        for (auto* obj : selection) {
            objectInfo += fmt::format("[id={}, x={:.0f}, y={:.0f}] ",
                                      obj->m_objectID, obj->getPositionX(), obj->getPositionY());
        }
        std::string systemPrompt = fmt::format(
            "You design NON-GAMEPLAY decorative objects for Geometry Dash 2.2091. "
            "Return ONLY a JSON object {{\"objects\":[{{\"id\":503,\"dx\":0,\"dy\":35,\"scale\":1,\"rotation\":0}}]}}. "
            "dx/dy are WORLD-UNIT OFFSETS relative to the selected anchor ({:.0f},{:.0f}), NOT absolute positions. "
            "Allowed decoration IDs ONLY: 495 pulsing square, 496 pulsing hollow square, "
            "497 pulsing circle, 498 chain link, 499 chain base, 500 pipe, 501 pipe corner, "
            "502 decor corner, 503 straight medium glow, 504 outer corner glow, 505 inner corner glow. "
            "Use between 5 and {} objects, x offsets within [-240,240], y offsets within [-180,180], "
            "scale between 0.3 and 2.0. Avoid covering gameplay hazards, portals, or the path; "
            "emphasize readable edge/glow accents; do not change original objects. "
            "Selected: {}. User request: {}",
            m_anchor.x, m_anchor.y, limit, objectInfo, userPrompt
        );
        auto req = web::WebRequest();
        req.header("Content-Type", "application/json");
        matjson::Value requestData;
        std::string url;
        if (provider == "Gemini") {
            url = "https://generativelanguage.googleapis.com/v1beta/models/" +
                  model + ":generateContent";
            req.header("x-goog-api-key", key);
            requestData = matjson::makeObject({
                {"contents", asArrayValue({
                    matjson::makeObject({
                        {"parts", asArrayValue({matjson::makeObject({{"text", systemPrompt}})})}
                    })
                })},
                {"generationConfig", matjson::makeObject({
                    {"responseMimeType", "application/json"},
                    {"maxOutputTokens", 2048}
                })}
            });
        } else if (provider == "Claude") {
            url = endpointFor(provider);
            req.header("x-api-key", key);
            req.header("anthropic-version", "2023-06-01");
            requestData = matjson::makeObject({
                {"model", model},
                {"max_tokens", 2048},
                {"messages", asArrayValue({
                    matjson::makeObject({{"role", "user"}, {"content", systemPrompt}})
                })}
            });
        } else {
            url = provider == "Custom (OpenAI-compatible)" ?
                Mod::get()->getSettingValue<std::string>("custom-endpoint") :
                endpointFor(provider);
            if (!validCustomURL(url)) {
                status("Custom endpoint must be a trusted HTTPS URL");
                return;
            }
            req.header("Authorization", "Bearer " + key);
            requestData = matjson::makeObject({
                {"model", model},
                {"messages", asArrayValue({
                    matjson::makeObject({{"role", "user"}, {"content", systemPrompt}})
                })}
            });
        }
        if (url.empty()) {
            status("Unsupported provider - choose one in settings");
            return;
        }
        // Explicitly serialize the final request body so we can validate
        // the exact JSON object before Geode sends it.
        if (provider != "Gemini") {
            // OpenAI-compatible and Anthropic APIs require a model field.
            requestData.set("model", model);
        }
        auto serializedBody = requestData.dump(matjson::NO_INDENTATION);
        auto validatedBody = matjson::parse(serializedBody);
        if (validatedBody.isErr()) {
            status("masuAI: could not serialize JSON");
            return;
        }
        if (provider != "Gemini" &&
            validatedBody.unwrap()["model"].asString().unwrapOr("") != model) {
            status("masuAI: model missing from request JSON");
            return;
        }
        // Do not log request body: it may contain personal level details.
        req.bodyString(serializedBody);
        auto outgoingBody = req.getBody();
        if (!outgoingBody || outgoingBody->empty()) {
            status("masuAI: HTTP body is empty");
            return;
        }
        req.timeout(asp::Duration::fromSecs(45));
        m_busy = true;
        status("masuAI: generating decorations...");

        m_request.spawn("Generate GD decorations", req.post(url),
            [this, limit, provider](web::WebResponse response) {
                m_busy = false;
                if (!response.ok()) {
                    std::string reason = "Unknown API error";
                    auto err = response.json();
                    if (err.isOk()) {
                        reason = err.unwrap()["error"]["message"].asString().unwrapOr(reason);
                    }
                    if (reason.size() > 260) reason.resize(260);
                    for (char& c : reason) {
                        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
                    }
                    status(fmt::format("masuAI HTTP {}", response.code()).c_str());
                    FLAlertLayer::create(
                        "masuAI API error",
                        fmt::format("HTTP {}: {}", response.code(), reason),
                        "OK"
                    )->show();
                    return;
                }
                auto decoded = response.json();
                if (decoded.isErr()) {
                    status("Invalid JSON from AI server");
                    return;
                }
                auto text = extractAIText(decoded.unwrap(), provider);
                auto plan = parseDecorationText(text, limit);
                if (plan.empty()) {
                    status("No valid decorative objects returned");
                    return;
                }
                if (!m_ui || !m_ui->m_editorLayer) {
                    status("Editor closed before result arrived");
                    return;
                }
                auto* layer = m_ui->m_editorLayer;
                int added = 0;
                for (auto const& dec : plan) {
                    auto position = CCPoint{m_anchor.x + dec.dx, m_anchor.y + dec.dy};
                    if (auto* placed = layer->createObject(dec.id, position, true)) {
                        placed->setScale(dec.scale);
                        placed->setRotation(dec.rotation);
                        // Add only if createObject did not already insert into the array.
                        if (layer->m_objects && !layer->m_objects->containsObject(placed)) {
                            layer->m_objects->addObject(placed);
                        }
                        ++added;
                    }
                }
                layer->updateOptions();
                status(added ? "Decorations added - save your level" : "Nothing placed");
                log::info("AutoDecor added {} decorative objects", added);
            }
        );
    }

public:
    static DecorPopup* create(EditorUI* editorUI) {
        auto* popup = new DecorPopup();
        if (popup && popup->init(editorUI)) {
            popup->autorelease();
            return popup;
        }
        CC_SAFE_DELETE(popup);
        return nullptr;
    }
};

class $modify(MasuAutoDecorEditor, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setID("masu-autodecor-menu"_spr);
        auto sprite = ButtonSprite::create("AI Deco", "goldFont.fnt", "GJ_button_01.png");
        sprite->setScale(0.6f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this,
                                                    menu_selector(MasuAutoDecorEditor::onAutoDecor));
        button->setPosition({size.width - 45.f, size.height - 34.f});
        menu->addChild(button);
        addChild(menu, 200);
        return true;
    }

    void onAutoDecor(CCObject*) {
        if (auto* popup = DecorPopup::create(this)) popup->show();
    }
};
