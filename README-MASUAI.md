# masu AutoDecor AI v0.2.0 - masuAI multiprovider edition

This update replaces the previous Gemini-only connection with a **bring your own key** setup. This is a source-code update, **not** a prebuilt or tested `.geode` binary.

## Supported request/response formats

- Native Gemini `generateContent`
- Native Claude (Anthropic) `messages`
- OpenAI **Chat Completions**: OpenAI, Groq, OpenRouter, DeepSeek
- Custom HTTPS endpoint that follows the OpenAI Chat Completions format

Other APIs are **not guaranteed** to work by pasting their API key alone. Pick the matching provider and enter its exact model ID. Providers may have their own account and usage requirements.

## Usage

Geode > Mods > masu AutoDecor AI > Settings:
1. Select **masuAI Provider**.
2. Enter the provider's **masuAI Model ID** (examples below are not guaranteed to be available in your account).
3. Enter **your own** **masuAI API Key** on your device (do not paste it in GitHub or chat).
4. Only for custom: set the full trusted HTTPS endpoint URL.
5. Open Geometry Dash editor, select some objects, use **AI DECO**.

Common endpoint formats handled automatically:
- OpenAI: `https://api.openai.com/v1/chat/completions` (example model: `gpt-4.1-mini`)
- Groq: `https://api.groq.com/openai/v1/chat/completions` (example model: `openai/gpt-oss-20b`)
- OpenRouter: `https://openrouter.ai/api/v1/chat/completions` (enter an account-available model)
- DeepSeek: `https://api.deepseek.com/chat/completions` (example model: `deepseek-flash`)
- Gemini: `https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent` (enter a currently available Gemini model)
- Claude: `https://api.anthropic.com/v1/messages` (enter a currently available Claude model)

## Security and limitations

- The key is **BYOK**: each user uses their own API account; it is not a shared/free key.
- Stored in Geode's normal mod setting (not encrypted or masked); do not livestream the settings or share debug logs that contain credentials. Each API service may charge for usage.
- Custom endpoints must use HTTPS. Verify the domain before using an API key.
- Only a limited allowlist of visual object IDs is allowed. Back up levels before testing: decorations may still affect editor performance or need manual fixes.
- This package is source-only. Build through existing GitHub Actions, and confirm actual behavior on the game/version/OS.
- Do not edit your `mod.json` setting to paste an actual secret into source before committing.
