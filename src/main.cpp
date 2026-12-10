// masu AutoDecor AI — independently authored Geode v6 proof of concept.
// Scope: select editor objects, request a plan from Groq API,
// validate a strict decorative object allowlist, and place additions.
// This version still requires Geode build and real-device validation.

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
            case 503: case 504: case 505:
                return true;
            default: return false;
        }
    }

    // Future object and trigger adapters must be registered individually here.
    // Do not equate a valid numeric ID with a safe/fully configured GD trigger.
    bool isSupportedObject(int id) { return isSafeDecoration(id); }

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

    matjson::Value asArrayValue(std::initializer_list<matjson::Value> values) {
        return matjson::Value(std::vector<matjson::Value>(values));
    }

    // Parse only decoration-plan JSON and enforce a local object ID allowlist.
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
            if (!isSupportedObject(id)) continue;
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
            Decoration candidate{id,
                           clampf(static_cast<float>(dx), -240.f, 240.f),
                           clampf(static_cast<float>(dy), -180.f, 180.f),
                           clampf(static_cast<float>(scale), 0.25f, 1.25f),
                           clampf(static_cast<float>(rotation), -360.f, 360.f)};
            // Reject repeats and dense stacks even if the model asks for them.
            bool overlapping = false;
            for (auto const& existing : out) {
                auto x = existing.dx - candidate.dx;
                auto y = existing.dy - candidate.dy;
                if (x * x + y * y < 24.f * 24.f) { overlapping = true; break; }
            }
            if (!overlapping) out.push_back(candidate);
        }
        return out;
    }

    // Groq uses the OpenAI-compatible Chat Completions response envelope.
    std::string extractGroqText(matjson::Value const& response) {
        auto choicesResult = response["choices"].asArray();
        if (choicesResult.isErr()) return "";
        auto const& choices = choicesResult.unwrap();
        if (choices.empty()) return "";
        return choices.front()["message"]["content"].asString().unwrapOr("");
    }

    // Groq supports strict JSON schema for GPT-OSS 20B/120B, and JSON object
    // mode for other compatible models. The strict schema prevents invented IDs
    // and missing object fields from silently breaking the decoration parser.
    matjson::Value groqResponseFormat(std::string const& model) {
        if (model != "openai/gpt-oss-20b" && model != "openai/gpt-oss-120b") {
            return matjson::makeObject({{"type", "json_object"}});
        }
        auto schema = matjson::makeObject({
            {"type", "object"},
            {"properties", matjson::makeObject({
                {"objects", matjson::makeObject({
                    {"type", "array"},
                    {"items", matjson::makeObject({
                        {"type", "object"},
                        {"properties", matjson::makeObject({
                            {"id", matjson::makeObject({
                                {"type", "integer"},
                                {"enum", asArrayValue({503,504,505})}
                            })},
                            {"dx", matjson::makeObject({{"type", "number"}})},
                            {"dy", matjson::makeObject({{"type", "number"}})},
                            {"scale", matjson::makeObject({{"type", "number"}})},
                            {"rotation", matjson::makeObject({{"type", "number"}})}
                        })},
                        {"required", asArrayValue({"id", "dx", "dy", "scale", "rotation"})},
                        {"additionalProperties", false}
                    })}
                })}
            })},
            {"required", asArrayValue({"objects"})},
            {"additionalProperties", false}
        });
        return matjson::makeObject({
            {"type", "json_schema"},
            {"json_schema", matjson::makeObject({
                {"name", "gd_decoration_plan"},
                {"strict", true},
                {"schema", schema}
            })}
        });
    }

}

class DecorPopup : public FLAlertLayer {
protected:
    EditorUI* m_ui = nullptr;
    TextInput* m_textInput = nullptr;
    CCLabelBMFont* m_status = nullptr;
    async::TaskHolder<web::WebResponse> m_request;
    bool m_busy = false;
    std::vector<Decoration> m_pending;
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

        auto instruction = CCLabelBMFont::create("Select objects - Japanese prompts OK", "chatFont.fnt");
        instruction->setScale(0.65f);
        instruction->setPosition({center.x, center.y + 49.f});
        addChild(instruction);

        m_textInput = TextInput::create(300.f, "Type Japanese or English instructions", "chatFont.fnt");
        m_textInput->setPosition({center.x, center.y + 13.f});
        m_textInput->setString("blue neon, sparse and clean");
        addChild(m_textInput);

        m_status = CCLabelBMFont::create("masuAI / Groq: set API key and model in Settings", "chatFont.fnt");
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
        generate->setPosition({18.f, -77.f});
        buttons->addChild(generate);

        auto applySprite = ButtonSprite::create("Apply", "goldFont.fnt", "GJ_button_02.png");
        applySprite->setScale(0.78f);
        auto apply = CCMenuItemSpriteExtra::create(applySprite, this,
                                                     menu_selector(DecorPopup::onApply));
        apply->setPosition({113.f, -77.f});
        buttons->addChild(apply);

        auto closeSprite = ButtonSprite::create("Close", "goldFont.fnt", "GJ_button_06.png");
        closeSprite->setScale(0.75f);
        auto closeButton = CCMenuItemSpriteExtra::create(closeSprite, this,
                                                         menu_selector(DecorPopup::onClosePressed));
        closeButton->setPosition({-108.f, -77.f});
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
            status("Generating... please do not close");
            return;
        }
        setTouchEnabled(false);
        removeFromParentAndCleanup(true);
    }

    // Explicit apply: this is a TEXT PLAN confirmation, not a rendered visual preview.
    // Generation never modifies the level until Apply is pressed.
    void onApply(CCObject*) {
        if (m_busy) { status("Please wait for generation"); return; }
        if (m_pending.empty()) { status("Generate a preview plan first"); return; }
        if (!m_ui || !m_ui->m_editorLayer) {
            m_pending.clear(); status("Editor is no longer available"); return;
        }
        auto* layer = m_ui->m_editorLayer;
        int added = 0;
        for (auto const& dec : m_pending) {
            auto position = CCPoint{m_anchor.x + dec.dx, m_anchor.y + dec.dy};
            if (auto* placed = layer->createObject(dec.id, position, true)) {
                placed->setScale(dec.scale);
                placed->setRotation(dec.rotation);
                if (layer->m_objects && !layer->m_objects->containsObject(placed)) {
                    layer->m_objects->addObject(placed);
                }
                ++added;
            }
        }
        m_pending.clear();
        layer->updateOptions();
        status(added ? "Applied. Check and save the level" : "Nothing placed");
    }

    void onGenerate(CCObject*) {
        if (m_busy) return;
        m_pending.clear();
        if (!m_ui || !m_ui->m_editorLayer) {
            status("Editor unavailable");
            return;
        }
        std::string key = Mod::get()->getSettingValue<std::string>("ai-key");
        std::string model = Mod::get()->getSettingValue<std::string>("ai-model");
        if (key.empty()) {
            status("Set your Groq API key in mod settings");
            return;
        }
        if (!validModel(model)) {
            status("Set a valid Groq model ID in settings");
            return;
        }
        std::string userPrompt = m_textInput->getString();
        if (userPrompt.empty()) {
            status("Enter a decoration request");
            return;
        }
        // UTF-8 Japanese prompts are passed through unchanged.
        if (userPrompt.size() > 2400) {
            status("Instruction too long (2400-byte limit)"); return;
        }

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

        int limit = std::clamp(Mod::get()->getSettingValue<int>("max-deco"), 1, 30);
        std::string objectInfo;
        for (auto* obj : selection) {
            objectInfo += fmt::format("[id={}, x={:.0f}, y={:.0f}] ",
                                      obj->m_objectID, obj->getPositionX(), obj->getPositionY());
        }
        // The design brief can be Japanese. Limit is deliberately small: quality over volume.
        std::string systemPrompt = fmt::format(
            "You are masuAI, a Japanese-language Geometry Dash 2.2091 design assistant. "
            "Understand natural Japanese or English commands, including complex style descriptions. "
            "Return only structured decoration-plan JSON matching the schema. "
            "Supported actions in THIS installed engine are only sparse decorative accents. "
            "Do NOT pretend to recolor, edit gameplay, create cameras, shaders, or triggers. "
            "Treat references to famous levels as aesthetic inspirations, not exact copies. "
            "Make elegant sparse accents, never a wall of white pieces. "
            "Only IDs 503, 504, 505 are currently supported. "
            "Place 1..{} objects, with at least 24 world units between accents. "
            "Prefer small scale 0.25..1.25 and avoid hazard edges and player paths. "
            "Offsets dx [-240,240], dy [-180,180] relative to anchor ({:.0f},{:.0f}). "
            "Do not add huge scattered clusters. Variation should be intentional. "
            "Selected object snapshot: {}. User instruction (UTF-8): {}",
            limit, m_anchor.x, m_anchor.y, objectInfo, userPrompt
        );
        // Groq-only: credentials are never sent to other AI providers.
        constexpr char const* groqURL = "https://api.groq.com/openai/v1/chat/completions";
        auto req = web::WebRequest();
        req.header("Content-Type", "application/json");
        req.header("Authorization", "Bearer " + key);
        matjson::Value requestData = matjson::makeObject({
            {"model", model},
            {"messages", asArrayValue({
                matjson::makeObject({{"role", "user"}, {"content", systemPrompt}})
            })},
            {"response_format", groqResponseFormat(model)},
            {"max_completion_tokens", 4096}
        });
        if (model == "openai/gpt-oss-20b" || model == "openai/gpt-oss-120b") {
            requestData.set("reasoning_effort", "low");
        }
        auto serializedBody = requestData.dump(matjson::NO_INDENTATION);
        auto validatedBody = matjson::parse(serializedBody);
        if (validatedBody.isErr() ||
            validatedBody.unwrap()["model"].asString().unwrapOr("") != model) {
            status("masuAI: Groq request JSON is invalid");
            return;
        }
        req.bodyString(serializedBody);
        auto outgoingBody = req.getBody();
        if (!outgoingBody || outgoingBody->empty()) {
            status("masuAI: HTTP request body is empty");
            return;
        }
        req.timeout(asp::Duration::fromSecs(45));
        m_busy = true;
        status("masuAI / Groq: generating decorations...");

        m_request.spawn("Generate GD decorations", req.post(groqURL),
            [this, limit](web::WebResponse response) {
                m_busy = false;
                if (!response.ok()) {
                    // Show provider diagnostic without logging keys or request data.
                    std::string reason = "Check Groq API key / model / limits";
                    auto errorJSON = response.json();
                    if (errorJSON.isOk()) {
                        reason = errorJSON.unwrap()["error"]["message"].asString().unwrapOr(reason);
                    }
                    if (reason.size() > 230) reason.resize(230);
                    for (char& ch : reason) {
                        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
                    }
                    status(fmt::format("Groq HTTP {}", response.code()).c_str());
                    FLAlertLayer::create(
                        "masuAI / Groq API Error",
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
                auto text = extractGroqText(decoded.unwrap());
                if (text.empty()) {
                    status("Groq returned no text. Check model output.");
                    return;
                }
                auto plan = parseDecorationText(text, limit);
                if (plan.empty()) {
                    // JSON might be malformed, empty, or contain disallowed IDs.
                    auto parsed = matjson::parse(text);
                    if (parsed.isErr()) {
                        status("Groq response was not valid JSON");
                    } else {
                        status("Groq returned no allowed decoration objects");
                    }
                    return;
                }
                if (!m_ui || !m_ui->m_editorLayer) {
                    status("Editor closed before result arrived");
                    return;
                }
                m_pending = std::move(plan);
                status(fmt::format("Plan: {} accents. Apply to place", m_pending.size()).c_str());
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
