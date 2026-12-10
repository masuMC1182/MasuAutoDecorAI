# masu AutoDecor AI v0.3.0 – Groq only

This package upgrades the existing v0.2.x source project to **Groq-only masuAI**.

## Changes

- Removed API provider and custom endpoint selection; no OpenAI, Gemini, Claude, DeepSeek or OpenRouter requests.
- Always POSTs to `https://api.groq.com/openai/v1/chat/completions`.
- Keeps the existing Geode settings keys `ai-key`, `ai-model`, `max-deco`, so users can keep their Groq key and model when upgrading if Geode preserves settings.
- Default Groq model ID `openai/gpt-oss-20b`. This is an OpenAI-open-weight *model name hosted on Groq*, not an OpenAI API charge.
- For GPT-OSS 20B / 120B, requests strict JSON schema; for other Groq models, requests JSON object mode.
- Better error text for invalid JSON, empty output, or returned objects outside the safe allowlist (495–505).
- No API key is included in the package. Each user brings their own, and standard Geode settings are **not encrypted**.

## Updating from Termux

1. Back up your project or commit.
2. Unzip the archive contents **into** `~/GDAutoDecor` (it contains `src/main.cpp`, `mod.json`, `README-GROQ.md`).
3. Run `python tools/check_project.py` and `git diff --check`.
4. Commit and push to trigger GitHub Actions, then download and install the resulting `.geode` build.

**Not compile-tested or device-tested** in this environment; if GitHub Actions fails, use the first error from its logs. Existing in-game `AI Deco` button is retained.

Groq docs: https://console.groq.com/docs/structured-outputs
