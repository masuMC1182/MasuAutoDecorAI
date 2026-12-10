# masu AutoDecor AI Ultimate — v0.5.0 開発基盤

## このZIPの状態

- v0.4.0のGroq専用Geode MODソースを引き継いだ更新版。
- 日本語の自由指示をGroqに送り、3種類の装飾（ID 503–505）の**配置案をテキストで確認してから**適用する。
- 今回追加した `tools/plan_validator.py` は、色変更・移動・回転・グループ・カメラ・シェーダー・トリガーなどの将来の命令形式を検証する**オフライン開発ツール**。Geometry Dash内ではまだ実行しない。
- 画面の「Plan」は**数の表示だけ**で、完成した装飾の見た目を表示するレンダリングプレビューではない。
- **全オブジェクト・全トリガー対応は未完成**。IDだけ自由に指定させるとゲームプレイが壊れるため、型ごとのアダプターを段階的に追加する。
- GeodeのネイティブビルドおよびGD実機動作は、この環境では未検証。

## Termuxで更新

```bash
cd ~/GDAutoDecor
cp src/main.cpp ~/main.cpp.before-v050.bak
cp mod.json ~/mod.json.before-v050.bak
unzip -o ~/storage/downloads/MasuAutoDecorAI_Ultimate_v0.5.0_Source.zip -d .
python tools/check_project.py
python tools/plan_validator.py examples/japanese_request.json
git diff --check
git add src/main.cpp mod.json tools/plan_validator.py examples/japanese_request.json README-ULTIMATE-JA.md
git commit -m "Add Ultimate command validation foundation v0.5.0"
git push origin main
```

The example should accept one safe glow object and mark 3 unsupported actions as plan-only. Never put API keys in commits.

## 次に必要な本実装

1. GD 2.2091の全オブジェクトID・パラメータの正確な分類表と検証。
2. C++側のコマンドディスパッチャーと、トリガー固有設定のアダプター。
3. 色チャンネル設定・グループID・Undo記録・物理的なプレビュー。
4. ステージ単位での安全なバッチ編集と重い演出のLDM生成。
5. 5プラットフォームでのビルドとステージ複製環境での実機テスト。
