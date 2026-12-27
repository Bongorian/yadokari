# YADOKARI 取扱説明書

MASCHINE MK3 と Raspberry Pi 4／5（RAM 4 GB 以上）で演奏するためのガイドです。初めて使う方は[接続と起動](device-start.md)から始めてください。

[English](user-manual.md) · [操作表](manual/controls.tsv) · [パッドの色と明るさ](led-behavior.md) · [基板別の発音条件](known-limitations.md#performance-ceiling) · [更新手順](firmware-updates.md)

更新前に DATA 全体を別の場所へ保存してください。1.6.0 に戻す場合は更新前のコピーを使います。[TALK の保存互換性](known-limitations.md#content-and-formats)と[旧カードでの基板確認](known-limitations.md#updates-and-signing)も参照してください。

---

## 目次

- [1. 最初に知っておくこと](#1-最初に知っておくこと)
- [2. パネルと画面の読み方](#2-パネルと画面の読み方)
  - [Page Map](#page-map)
- [3. まず1小節の曲を作る](#3-まず1小節の曲を作る)
- [4. サンプルから作る／DRUM KITで作る](#4-サンプルから作るdrum-kitで作る)
- [5. 音声を録る：4種類を使い分ける](#5-音声を録る4種類を使い分ける)
- [6. ClipからScene、Sceneから1曲へ](#6-clipからscenesceneから1曲へ)
  - [Scene Morph](#scene-morph)
- [7. ミックス、Automation、演奏効果](#7-ミックスautomation演奏効果)
  - [LIVE FX のタイミング](#live-fx-のタイミング)
- [8. 保存して再開する／PCへ持ち出す](#8-保存して再開するpcへ持ち出す)
- [9. 外部MIDI機器と連携する](#9-外部midi機器と連携する)
- [10. 実例：1曲を通して作る](#10-実例1曲を通して作る)
- [音源の詳細](#音源の詳細)
  - [追加音源 RESONATOR / TEXTURE](#追加音源-resonator--texture)
  - [Plaitsの編集](#plaitsの編集)
  - [FM 6とDX7バンク](#fm-6とdx7バンク)
  - [SoundFontバンク](#soundfontバンク)
  - [大きいSoundFontを開くとき](#大きいsoundfontを開くとき)
  - [追加音源 ADDITIVE／PHASE DIST](#追加音源-additivephase-dist)
  - [LAYER](#layer)
  - [VA DUALの同時発音](#va-dualの同時発音)
  - [シンセ拡張の操作](#シンセ拡張の操作)
  - [LFOの拍同期](#lfoの拍同期)
  - [CHIMERA の声道を演奏する](#chimera-の声道を演奏する)
- [演奏機能の詳細](#演奏機能の詳細)
  - [音源別Morphと素材の持ち出し](#音源別morphと素材の持ち出し)
  - [音源ごとのLock・automation・Macro](#音源ごとのlockautomationmacro)
  - [TALK と母音パッド](#talk-と母音パッド)
  - [Vocoder INSERT](#vocoder-insert)
  - [STEPのTRACKER表示](#stepのtracker表示)
  - [MULTITIMBRAL](#multitimbral)
- [画面の読み方](#画面の読み方)
  - [拡張画面とノブ一覧](#拡張画面とノブ一覧)
  - [文字・凡例・一時表示](#文字凡例一時表示)
  - [アイコンの読み方](#アイコンの読み方)
  - [可視化の読み方](#可視化の読み方)
  - [操作文法](#操作文法)
  - [色・ピーク・サンプルの読み方](#色ピークサンプルの読み方)
  - [ステップのSLIDE／ACCENT](#ステップのslideaccent)
- [設定](#設定)
  - [明るさ・パッド感度・設定保持](#明るさパッド感度設定保持)
  - [入力ゲイン・チューナー](#入力ゲインチューナー)
  - [MIDI Local Control](#midi-local-control)
  - [ネットワークMIDI](#ネットワークmidi)
- [ファイル・接続・起動](#ファイル接続起動)
  - [DATAとファイルの整理](#dataとファイルの整理)
  - [Ethernetでファイルを追加・持ち出す](#ethernetでファイルを追加持ち出す)
  - [USB-C転送](#usb-c転送)
  - [画面とパッドの色](#画面とパッドの色)
  - [起動時の表示と標準データ](#起動時の表示と標準データ)
- [制限について](#制限について)


---

## 1. 最初に知っておくこと

本機は、<strong>16トラックでビートとメロディーを作り、ClipとSceneを演奏し、Songとして保存する楽器</strong>です。Pi上でLinuxやNIソフトウェアを動かす方式ではありません。MK3の2画面・8ノブ・16パッドを使います。

本書の画面はレンダラーで生成したイメージで、実機の写真ではありません。FILESなどの一覧に表示されるファイル名は説明用の例です。

### 用語と容量

| 用語 | 本機での意味 |
|---|---|
| Track 1–16 | 音源・サンプル・外部MIDIを担当する16本。A–Hは現在の層の8本。SHIFT+A–Hで1–8／9–16の層を切替えて選択 |
| Pattern 1–16 | 16トラック分の編集データ。各トラック最大256ステップ。通常の16分音符なら16ステップ＝4/4の1小節 |
| Clip | 各トラックがどのPatternを再生するか。トラックごとに異なるPatternを同時に鳴らせる |
| Scene 1–16 | 複数トラックのClip構成をまとめて呼び出すスナップショット |
| Song | 最大32セクションの曲構成。Sceneを並べる方法と、実演をArrangementとして記録する方法がある |
| DRUM KIT | 1トラック内に16パッドのドラム。A–Hが純正MASCHINEの「Group×16 Sound」になるわけではない |
| Group bus 1–8 | 複数Trackをまとめる音声バス。CHANNELのGroup系ページではA–Hで選択 |
| Sample asset | プロジェクトのWAV参照。最大64枠。Undo用に保持される素材も枠を使う |
| Automation / Macro / Lock | 2レーン／Track、8 Macro×4ルート、1ステップ最大4 Parameter Lock。音源固有のKit編集は別の表示・構造を持つ |

### 接続して音を出す

1. 既に準備済みのPiとMK3を使用します。MK3はPiのUSB-Aにつなぎ、MK3のLINE OUTをモニターへ、PHONESをヘッドホンへつなぎます。初回SD作成は[セットアップ](pi4-development-setup.md)を参照してください。
2. スピーカー側の音量を下げて起動します。画面が表示されたら、<strong>PAD MODE</strong>を押してパッドを鳴らします。保存済みプロジェクトによって最初の音源は変わります。
3. 音が出なければ<strong>CHANNEL</strong>でROUTINGへ移り、`MAIN`、`TRACK BUS`、Mute/Soloを確認します。Cueへ送った音はMainから出ません。
4. <strong>SETTINGS → 4-D左右でSYSTEM → Top7「DIAGNOSTICS」</strong>で接続状態を確認できます。`No audio`は音声デバイス未稼働で、パッドLEDが光ることだけでは出音の確認になりません。


---

## 2. パネルと画面の読み方

![操作パネル案内。画面部分はレンダラー生成。配置は説明図であり実機写真ではない。](manual/panel.svg)

<strong>Top1–Top8</strong>は左右の画面の上にある無印ボタンを左から数えたものです。<strong>K1–K8</strong>は画面の下の8ノブです。Topの役割は画面上端、Kの名前と現在値は下端2行に常時表示します。触れる／回したセルにARCが重なり、離して約1.2秒後にARCだけが消えます。`SHIFT + Top1`はSHIFTを押し続けてTop1を押す操作です。

<strong>Pad1は左下、Pad16は右上</strong>です。STEPの16個のセルもこの番号で入力します。ノブ操作中はヘッダーのTrackとPattern、音源名を確認します。<strong>編集Patternと実際に再生中のClipは異なることがあります。</strong> 値を変えても音が変わらないときは最初にここを確認してください。

| 実ボタン | 動作 | 併用操作・注意 |
|---|---|---|
| PAD MODE / KEYBOARD / CHORDS / STEP | Track／Kit演奏、音階演奏、和音演奏、ステップ入力 | PADでKit選択中は16パッドがKitの音。通常TrackではパッドがTrackを鳴らす |
| A–H | 現在層のTrackを選ぶ | SHIFT+A–Hで層を切替え、その層を保持。約400ms保持でMIXERをPeek、離すと元の編集画面と元のTrackへ戻る |
| SHIFT + PAGE RIGHT を保持 | 現在の画面のHELPを開く | 4-Dを回すと説明とTop・ノブの割り当てを表示。SHIFTを離すと通常の割り当てを確認できる。PAGE RIGHTを離して復帰 |
| SELECT + KEYBOARD | パッドで弾くTrackを固定 | 他のTrackの音やFXを編集しながら弾ける。左画面に演奏先を表示。同じ組み合わせか物理パッドモードボタンで解除 |
| MUTE / SOLO / SELECT + A–H | TrackのMute／Solo／選択してCLIPへ | KitでもTrack単位。CHANNELのGroup系ページではGroup bus 1–8選択を優先 |
| STEP再押下／長押し | 短い再押下で16 STEP → 64 STEP → TRACKER | 約400ms保持でノート編集。SHIFT+Top4も同じ表示循環 |
| PLUG-IN | SYNTHを開く | SYNTHで再押下するとENGINE。SHIFT+PLUG-INは音源を順送り |
| CHANNEL | ROUTINGとFXを切り替える | 他ページからはROUTING。GROUP FX内ならTop1「MAIN / CUE」で録音ページへ |
| MIXER | MIXER | パッドを押すとTrackのMuteを切り替える |
| ARRANGER / PATTERN / SCENE | SONG / CLIP / SCENE | ARRANGERはCLIPではない |
| BROWSER / SAMPLING | PRESETS / SAMPLER | SAMPLINGは押しただけでは録音を開始しない |
| AUTO / MACRO | MODULATION / PERFORMのMACROS | AUTOを押すだけでノブの自動記録が始まるわけではない |
| FILE | FILES | SHIFT+FILEで通常保存 |
| SETTINGS | 設定 | SHIFT+SETTINGSは停止中に更新確認。制作中のページ移動用には使わない |
| VOLUME / SWING / TEMPO | 押しながら4-Dを回すと、その値を変更 | ボタンを離すと4-Dは通常の役割へ戻る |
| 4-D回転／上下 | 画面に応じてStep、Clip、Scene、Fileなどを選ぶ | 押下で実行・編集。左右はページ移動。FILESでは親／Open |
| 独立したページ左右ボタン | ページ・サブページ・フォーカスの履歴を戻る／進む | 両方を約400ms保持でPADへHOME、再度でRETURN。4-D左右による画面内移動とは別 |
| SELECT + Pad | 発音や起動をせず対象選択 | <strong>SCENEでは保存</strong>。KitのSTEPではKit pad選択。画面によって意味が異なる |
| MUTE / SOLO + Pad | Mute / Solo切替 | Kitを選んでいる場合はKit padが対象 |
| DUPLICATE | STEPでは次のStepへ複製、他ではPattern複製 | SHIFT+DUPLICATEは長さ倍化。Patternコピー／貼付けはCLIPのCOPY／PASTEを使う |
| ERASE + STEP Pad | 該当Stepを消す | SHIFT+ERASEは選択StepのLock消去。SCENEではChain消去 |
| ノブtouch + ERASE | 宣言されたパラメータの初期値へ戻す | ERASE: RESETがヒント。複数touchはまとめてUndo可能。選択／移動ノブは対象外 |
| EVENTS / SHIFT+EVENTS | Undo / Redo | 全ページ共通。確認画面・名前入力中はその入力所有者を優先 |
| FIXED VEL | 固定Velocity ON/OFF | 弱打・強打によらない一定Velocityで演奏。解除でPad感度設定へ戻る |
| PLAY / STOP / RESTART | 再生／停止／先頭再開 | PLAYは通常先頭から。SHIFT+RESTARTは次の小節頭に再開予約、SHIFT+STOPはPanic |
| REC | SAMPLER以外はノート記録ON/OFF | SAMPLERでは選択busの音声録音。SHIFT+RECはSAMPLERならInput録音、それ以外はCount-inノート録音 |
| TAP / SHIFT+TAP | Tap tempo / メトロノームON/OFF | STEPのSHIFT操作でClick出力先とCount-in設定 |
| NOTE REPEAT | 押している音を反復 | SHIFT+NOTE REPEATはArp。上部キーでレート、K1–K4で表示された設定 |
| FOLLOW | STEP再生位置の表示追従 | SCENEのTop1「FOLLOW」とは別 |
| PERFORM / Smart Strip | 演奏ページ。Top8でLOOPER、SHIFT+Top8でLIVE TOOLS | PITCH／MOD／NOTESは他の編集画面でも演奏可能 |

パッド表面の副印字（Undo、Redo、Quantizeなど）がすべて対応するわけではありません。Undoは<strong>EVENTS</strong>、Redoは<strong>SHIFT+EVENTS</strong>です。確認画面は<strong>4-D押込みで確定、左で取消</strong>。進行中の処理は取消だけ可能です。ノブのPAN等は、低速で中央を跨ぐと中央へ吸着し、高速回転では通過します。


---

### Page Map

SHIFT + PAGE RIGHTを押しながら4-Dを押すと、全20ページを一覧できます。PAGE RIGHTを押したまま、4-Dを回すと番号順に、上下左右に倒すと行や列ごとに移動します。左端に短い縦線があるのが現在のページ、背景が反転しているのが移動先です。もう一度4-Dを押すと決定し、決定前にPAGE RIGHTを離すと取り消します。

![Page Map](manual/page-map.png)

#### 20画面のパッド早見表

左画面の下段にある `PADS` が現在の操作です。鍵盤固定やMUTE／SOLOで役割が変わると表示も切り替わります。

| 画面 | パッドでできること |
|---|---|
| PAD・SYNTH・FX | Trackを演奏。PADとFXのKit編集では各打楽器を演奏 |
| KEYBOARD・CHORDS | 単音・和音を演奏。STEPの和音編集中は構成音を変更 |
| STEP・GENERATE | ステップの入力、パルス数やセルの選択 |
| CLIP・SCENE | 起動。SELECT併用でPattern選択・Scene保存、SHIFT併用で停止・Chain追加 |
| SONG・MIXER | Songの区間ごとの対象設定、Trackミュート |
| SAMPLER・PRESETS | スライスやKitを演奏、プレビュー中の音色を試奏 |
| PROJECT・FILES | 素材またはファイルを選択 |
| ROUTING・MODULATION | Track、ステップ、セル、割り当て先や音階を選択 |
| PERFORM | 演奏効果、モーフ、対象Track、鍵盤などをページに応じて操作 |
| SETTINGS・DIAGNOSTICS | 設定ページの選択と打鍵テスト。診断画面では通常の打鍵は無効 |

#### 鳴らない音を切り分ける

発音枠が足りないと、画面にTrack番号と対処法が約1.5秒表示されます。Trackを弾くか選択する配置では該当パッドも橙色になります。WAVE LIMITならまずUNISONを下げます。CHIMERAではTALKとUNISONの組み合わせを確認します。

**MIXER → SIGNAL** の `NATIVE` はRESONATOR／TEXTUREで処理枠を確保したTrack数、`LIMIT` は要求が通らなかったTrack数です。`HELD` は変更前の音で続行し、両方の数に含まれます。`FULL` は処理枠を確保できていません。繰り返すフレーズにはTop5 FREEZE、鍵盤を弾き続けたいときは対応音源でTop6 TWINを使えます。

## 3. まず1小節の曲を作る

### 3-1. 新規プロジェクトとドラム

![PROJECT](manual/project.png)
![NEW確認](manual/new-confirm.png)

1. 残したい編集は<strong>SHIFT+FILE</strong>で保存し、完了表示を待ちます。
2. <strong>FILE → Top7 PROJECT → Top3「NEW」</strong>。工場Song棚 `FACTORY/DEMOS` にテンプレート曲がある場合は、<strong>EMPTY／テンプレート一覧</strong>が開きます。K1または4-Dで選び、<strong>Top1 OPEN</strong>。Top2 CANCELで戻れます。EMPTYを選ぶかテンプレートが0件なら、従来の<strong>CONFIRM／CANCEL</strong>へ進みます。既存編集の自動保存はありません。
EMPTYの16トラックはすべて **EMPTY**（無音・音源未割当）。テンプレートから始めても曲名は **Untitled** になり、初回保存は **SAVE AS** です。工場の元曲は上書きしません。

**デモ曲を演奏する**　初期状態でPLAYを押すと、Jetstream（`Startup.mgxs`、144 BPM）が始まります。NEWから選べる[全8曲](factory-library.md#demo-songs)はどれも8シーンでループします。Jetstream、Slipway、Paper-Kite、Moon-Poolは32小節です。トラック6をミュートすると、7の応答フレーズが聴き取りやすくなります。

次の4曲は28小節です。トラック1に標準WAVを使ったドラムキットが入っています。

| 曲 | BPM | 演奏のヒント |
|---|---:|---|
| Redline | 196 | ガバ。トラック2をミュートして戻すと、キックに歪んだ低音の尾が重なります。 |
| Foundry | 151 | ハードテクノ。トラック3のWEST COASTは15ステップのフレーズで、ドラムと少しずつずれます。 |
| Callsign | 132 | 2ステップ。トラック4のCHIMERAと5のVOSIMを交互にミュートすると、声の掛け合いを分けて聴けます。 |
| Drift | 82 | アンビエント。トラック1のWoodキットを鳴らしたまま6のTEXTUREをオン・オフし、打音が粒状に伸びる様子を聴き比べられます。 |

![NEWの選択リスト](manual/new-templates.png)

3. <strong>A → PLUG-IN → Top5 ENGINE</strong>。K2で<strong>DAISY ANALOG DRUMS</strong>を選び、<strong>4-D押込み</strong>で音色一覧へ進みます。<strong>Top2 ORIGINALS</strong>から<strong>Daisy Analog Kick → Top6 LOAD</strong>。選択だけでは鳴らず、聴きたいときだけ<strong>Top5 PREVIEW</strong>を押します。
4. <strong>STEP → Top1「1 - 16」</strong>。K1 `TEMPO`を120にし、<strong>Pad1・5・9・13</strong>で4つ打ちを入れ、<strong>PLAY</strong>。
5. <strong>B</strong>で別Trackへ。手順3と同じ入口で<strong>Daisy Analog Snare</strong>をLOADし、<strong>STEP → Pad5・13</strong>をONにします。
6. <strong>C</strong>へ<strong>Daisy Analog Hat</strong>をLOADし、<strong>STEP → Pad3・7・11・15</strong>。ハットのK3 `VELOCITY`を少し下げます。変更するStepはSHIFT+Padで選び、パッドから手を離してノブを回すと通常のStep項目を編集できます。

ドラムは単体PresetでもKitでも使えます。DAISY ANALOG／SYNTH DRUMSの単体PresetはVOICEも編集可能です。VA DUAL／FM 2 OPにもKick・Snare・Hat・Rim・Tomの工場Presetを用意しました。名前のVA／FM／Daisyが生成元です。FILESの<strong>FACTORY → PRESETS → DRUMS</strong>から直接LOADすることもできます。

1 Trackにまとめたい場合は<strong>FILE → FACTORY → KITS → VA + FM Percussion.mgxk → Top4 LOAD</strong>。Pad1–6はKick／Snare／Tick Hat／Air Hat／Rim／Tom、7–16は空です。<strong>SELECT+Pad</strong>で音を選び、SELECTを離してStepを入力します。このKitは実際のVA／FM出力をWAVに焼いたSampler Kitで、各Padのシンセノブを編集するものではありません。シンセから編集したいときは単体Presetを使います。旧KICK／SNARE／HI HAT／NOISEの独立エンジンは撤去しました。

![ENGINE](manual/source.png)
![STEP：K1 TEMPO、K2 NOTE、K3 VELOCITY、K4 GATE、K5 CHANCE、K6 RATCHET、K7 MICRO、K8 LENGTH](manual/step.png)

**PAD → CLIP RHYTHM** では選択トラックを含む8トラックのクリップを縦に比較できます。同じ縦列が同じステップ番号です。発音位置と強弱を見比べ、キックとベースが重なる位置を探せます。

**STEP → NOTE ROLL** では高さが音程、横幅がゲートです。K6で連打を分け、K7で発音位置を前後にずらせます。背景の帯が編集位置、細い縦線が再生位置です。ロールには確率判定や演奏時の変化を加える前の入力内容を表示します。キット、サンプル、CHIMERAでは専用画面を表示します。

パッドを押し続けた状態のノブは、音色Lockなど別の編集になることがあります。<strong>普通の音符値を編集する場合は、Stepを選んだあとパッドを離す</strong>と迷いにくくなります。もう一度同じStep Padを押すとON/OFFが切り替わります。

### 3-2. ベースと和音

1. <strong>D → PLUG-IN</strong>で<strong>ACID BASS</strong>、または<strong>VA SAW</strong>を選びます。
2. <strong>STEP</strong>でPad1・7・9・15をON。SHIFT+Padでそれぞれ選び、K2 `NOTE`を変えてフレーズにします。音源の`ROOT`とStepの音高の組合せで鳴る高さが決まるため、画面と耳で確認してください。
3. <strong>PLUG-IN</strong>の`GENERATOR`／`TONE`／`ENVELOPE`で音色調整。ACIDのCUTOFF、RESONANCEを少しずつ変えます。SHIFT+ノブは選択StepのLockになるので、全体の音色を変えるときはSHIFTを離します。
4. <strong>E</strong>に和音向きの<strong>VA SAW</strong>等を用意し、<strong>CHORDS → Top1/2 SHAPE −/+ または K7 SHAPE</strong>などを選んでパッドを弾きます。KEYBOARDは単音の入力、CHORDSは和音入力です。

**KEYBOARDとCHORDSでは、選択色のパッドがルート音です。** ほかの音階音はトラックの種類を示す色で点灯します。発音中は緑、録音中は赤、予約中はアンバーの表示が優先します。

**KEYBOARD**の左Top1/2で21種のSCALEを巡回、Top3/4でOCTAVEを下げ／上げます。パッドは半音を吸着させる方式から、重複のない連続する16スケール音へ変更しました。上限を超えるパッドは空欄で発音しません。K2 ROOTは基準音とscaleのrootをまとめて変え、K3 SCALE、K4 OCTAVEでも調整できます。通常のK5 VELOCITYはTrackのベロシティ倍率です。Step和音編集中だけK5/6がSTEP VEL／STEP GATEになります。OCTAVEはTrackのROOTを変更せず、Songに保存されます。

**CHORDS**のTop1/2は13種のSHAPE、Top3/4は転回です。現在値は画面上部、各セルには和音名と音名が出ます。K7/8でも選択できます。SHIFT中の左TopはSCALE／OCTAVE。SCALE形のみダイアトニック三和音となり、MAJ7などの明示形は指定した音程を保ちます。押下中はKEYBOARDと同じ面・枠で強調されます。

**STEP → Top6 CHORD EDIT**で選択Stepの和音を編集します。パッドで音を追加／削除し、Top6でSTEPへ戻ります。主音を外すと残った音が主音になり、最後の音を外すとStepがOFFになります。KEYBOARDのSHIFT＋パッドも同じ編集を行い、画面はKEYBOARDのままです。右Top7/8 UNDO／REDOは維持します。

**音色選択**：PAD／KEYBOARD／CHORDのTop5 PRESETS（KitならKITS）、またはPLUG-IN→Top5 ENGINE→4-D押下で同じ一覧へ進みます。ENGINEには選択中エンジンの音色が下段に表示され、空ならNO SOUNDS FOR THIS ENGINEと表示します。既定音色はENGINEのTop5 DEFAULT SOUND。独立一覧はK1／4-D回転／Top3 PREV・Top4 NEXTで無音のまま選択します。選択だけでは試聴用の原本・素材を読み込みません。聴くときだけTop5 PREVIEWを押し、その後パッドで試奏します。別の行へ移ると試聴を停止し、次の音を自動では鳴らしません。Top6 LOADまたは4-D押込みで装着します。Top1 KIND、Top2 ORIGIN（MY VERSIONS／ORIGINALS）、K3 ENGINEで絞り込み、Top5 STOP PREVIEWで元の音へ戻します。Top8 BACK／ページ戻るは元画面へ戻り、再訪時は絞り込み・位置を復元します。BROWSERキーは索引のPRESETS／KITS、FILEキーはカードのFILESを開きます。一覧のTop7 FILESは選択行の実ファイルへ移動し、その行を選択します。SELECT＋4-D左右は画面を離れず現在種別の前後音色を装着します。SHIFT＋Top5 STORE FILE／Top6 STORE AS／Top7 DUPLICATEはファイル保存、STORE POOLは曲内256枠への保管です。

![ENGINE：選択した方式の音色が下段に並ぶ。リスト名は説明用の例。](manual/engine-sounds.png)

![独立PRESETS一覧：左Topで絞り込み・選択、右Topで試聴・装着・出口。](manual/presets.png)

ORIGINのMY VERSIONSはUser優先で、User版のない音色はFactoryを表示します。ORIGINALSはFactory原本を表示します。ENGINE下段で選んだ位置は一覧へ引き継ぎ、戻ると元の位置を復元します。


保存形式はMGXC13です。旧形式のファイルは移行せず、エラーを表示して現在の内容を保持します。KitのSMF／外部MIDIは境界でGM変換し、パッドの内部順序は変わりません。SMFで未対応の音はEmptyの空きTrackへ元のGM音高で退避し、空きがなければ件数を表示して落とします。Emptyには発音音源がないため、音源を装着してから聴いてください。SF2のbank 128はパッドのフレーズをGMキーへ変換し、旋律bankは変換しません。

![KEYBOARD](manual/keyboard.png)
![CHORDS](manual/chords.png)

![和音を鳴らしているパッド](manual/chords-held.png)

鍵盤の数字はパッド番号です。CHORDSでは手を離すと **PAD 1 PREVIEW**、押している間は **HELD PADS** に切り替わります。下線付きの鍵が和音の構成音です。転回形を変えて最低音を確認できます。CHORD EDITでは選択ステップに記録した音を表示します。

![ステップに和音を入力する](manual/step-chord-edit.png)

![User and Factory kits](manual/kits.png)

和音の保存・入力は最大8音／Stepですが、発音数は音源と共有ボイスの空きに依存します。Plaitsはモデル別のcostに従い最大1／2／4音となり、たとえばモデル8は最大2音です。追加DSPの4枠とweighted予算4を全Trackで共有します。全16Trackで同時に4音を保証しません。Creative系は単音のままです。

### 3-3. 手弾きを録る

![STEPのSHIFT操作：CLICK、COUNT、REC GRID/FREE、REPLACE/OVERDUB](manual/step-shift.png)

1. <strong>STEP + SHIFT + Top5</strong>で`REC: GRID`を選びます。自由なタイミングを残したい場合は`REC: FREE`。
2. <strong>SHIFT+Top6</strong>は`REC: OVERDUB`にします。`REC: REPLACE`はRECを入れたTrackの既存ノートを通過位置で消して入れ替えます。最初はOVERDUBを使います。
3. 必要なら<strong>SHIFT+TAP</strong>でクリック、<strong>STEP + SHIFT + Top2</strong>で`CLICK: CUE`または`MAIN`、<strong>SHIFT+Top3</strong>で`COUNT: 1 BAR`。
4. <strong>KEYBOARD</strong>または<strong>PAD MODE</strong>へ移り、<strong>REC → PLAY</strong>。または停止中に<strong>SHIFT+REC</strong>でCount-inつき記録開始。
5. 1小節弾いて<strong>REC</strong>を再度押し、記録を解除。<strong>STOP → PLAY</strong>で聴き直します。
6. EVENTSで直前の一打を録音した音長ごと取り消し、SHIFT+EVENTSで戻せます。テイク全体の取消はSELECT+EVENTS、やり直しはSELECT+SHIFT+EVENTSです。テイク操作には、その録音の編集が履歴に連続して残っている必要があります。音を押さえている間にフレーズを回転・置換した場合、音長の確定は独立した編集になることがあります。HELPには次のUndo対象を表示します。

このRECは<strong>音符の記録</strong>です。SAMPLER画面のRECは音声録音に切り替わります。Count-in中は弾けますがノートは記録されません。外部Clock追従中はCount-inを使いません。

### 3-4. ノリと音色の動きを付ける

| やりたいこと | 操作 | 聴くポイント |
|---|---|---|
| ハットに揺れ | STEPでSHIFT+K7 `SWING %` | 偶数側のタイミングが変わる |
| ときどき鳴る装飾 | 対象Stepを選びK5 `CHANCE`を下げる | 毎周鳴らない。Seed等の条件に従う |
| 細かい連打 | K6 `RATCHET`を増やす | Gateと重なりを聴く |
| 1打だけ暗くする | Step選択→PLUG-INのTONEでSHIFT+Cutoffノブ | 次のStepで基底／他の層に戻る |
| 16/32/64…Stepに伸ばす | STEPのK8 `LENGTH`、4-D左右でページ | ページ変更は長さ変更ではない |
| リズム生成 | VARIATION → GENERATE / RHYTHM | 現在Trackを書き換える。UNDO可能 |

KitではEUCLIDEANとDICEが現在選択中のPadを編集します。ROTATEはTrack内の全16 Padと共有ロック列を一緒に移動します。対象PadはSTEP＋SELECT＋Padで選びます。UNDOで戻せます。

![GENERATE](manual/generate.png)


---

## 4. サンプルから作る／DRUM KITで作る

### WAVを試聴して割り当てる

![ファイル一覧の例。現行の画面名は FILES です。](manual/browser.png)

1. <strong>FILE</strong>でFILESを開きます。4-D回転またはK1 `SELECT`で選択。Top1 `OPEN`でフォルダーへ、Top2 `UP`で親へ戻ります。WAVをOPENすると波形と詳細を開きます。試聴はTop3 PREVIEWです。
2. WAVを選び<strong>Top3「PREVIEW」</strong>。Cueへ鳴ります。K6 `CUE`とK7 `AUDITION LEVEL`を確認。Mainだけ聴いていると聞こえません。Top3 `STOP PREVIEW`で終了します。
3. K2 `LOAD TRACK`で割当先を確認し、<strong>Top4「LOAD」</strong>。TrackがSamplerになります。Kitを選んでいれば選択Kit padへの割当です。
4. <strong>SAMPLING</strong>へ移り、パッドで再生。Kなどの`SAMPLE ROOT`／`SAMPLE BPM`は素材のメタデータで、BPM自動解析や受信機からの値読戻しではありません。同じ素材を使う保存済みPresetや他Trackがある場合でも、ROOT／BPMの変更は選択中の作業音色だけへ分岐します。素材PCMを複製する操作ではなく、Undoで戻せます。

対応WAVはPCM8/16/24/32とFloat32。素材参照は保存時にコンテナ相対、実行時にDATAルートへ解決されます。音が鳴っているWAVをPCから同じ名前で上書きする運用は避け、別名で読み込みます。読み込み失敗時はメッセージと元のTrackを確認し、OPENを連打しないでください。

### トリム、スライス、ループ

![SAMPLER PLAYBACK](manual/sampler.png)
![TRIM](manual/trim.png)
![SLICES](manual/slices.png)

| 操作 | 手順 |
|---|---|
| 余分な前後を切る | SAMPLING → Top2 `TRIM` → K1 `START`、K2 `END`。K4 `FADE`、K5 `CROSSFADE`で境界を調整 |
| 自動スライス | Top3 `SLICES` → Top5 `AUTO CHOP` → Top1 CONFIRM。K1でSlice、K2/K3で境界を修正 |
| スライスをパッドへ | Top6 `MAP PADS` → Top1 CONFIRM（SHIFTなし）。DrumKitは同一Kit内の16 padへ、Samplerは選択素材のsliceを16 Trackへ割当て、Track設定と編集中patternのstepsを置換する。UNDOで戻せる。SHIFT+Top8 `CHOP STEPS` → Top1 CONFIRMは選択Trackのstep列へslice順のフレーズを配置する |
| WAV内のループを使う | WAVE面のSHIFT+Top8 `FILE LOOP` → Top1 CONFIRM。対応する前向き無限`smpl` loopのみ。SliceとReverseを解除。ループ前のアタックは再生しない |
| 波形・時間伸縮 | 4-D右でWAVEまで移動。Top5 `STRETCH`で確認画面。表示された比率を調整して実行／取消 |
| キー／Velocity範囲 | 4-D右でZONESへ。K5 `ZONE`、K6/K7範囲、K8 `ROOT`。4-D押下でKey/Velocity編集切替 |

![WAVE](manual/wave.png)
![ZONES](manual/zones.png)

ZONESで<strong>SHIFT+4-D押下</strong>は選択SliceのWARPを切り替えます。素材BPMとTempoに従う再生速度変更で、WAVE/STRETCHのオフライン処理とは別です。波形は素材のPreview/Load後に解析されます。FILESの一覧を開くだけでは素材の解析・試聴は始まりません。

鳴らしている最中に素材を差し替えても、保持中のノートは元の素材と音高基準のまま鳴り続け、新しく発音するノートから新しい素材を使います。

### DRUM KITの入力

1. ENGINEで<strong>DRUM KIT</strong>を選ぶか、FILESの<strong>Top8「FACTORY KIT」</strong>で既定の`FACTORY/KITS/Techno-01.mgxk`を読み込みます。カードにその素材が必要です。
2. <strong>PAD MODE</strong>では16個のパッドがKit内の音になります。A–Hは依然としてTrack選択です。
3. <strong>STEP + SELECT + Pad</strong>で編集するKit padを選びます。SELECTを離してStepを入力します。SamplerでもSELECT+Padで対象を選べます。
4. <strong>SAMPLING → LAYERS</strong>でVelocity layer等、<strong>CHANNELでFX → PAD INSERT</strong>でKit padのFX。画面上のPAD番号を常に確認します。
5. <strong>MUTE/SOLO + Pad</strong>はこのKit内部の音を対象にします。Kitを選んだままTrack muteのつもりで操作しないでください。


---

## 5. 音声を録る：4種類を使い分ける

| 機能 | 使う場面 | 保存先／結果 |
|---|---|---|
| REC INPUT / REC SOURCE | これから入る外部音・内部busを録音 | `RECORDINGS/Live-NNN.wav`。対象へ割当 |
| CAPTURE | 今鳴った音を最大4秒さかのぼる | `RECORDINGS/Take-NNN.wav`。通常録音とは別のRAM履歴 |
| RESAMPLE | 再生中の1–4小節を録音して素材化 | 通常録音と同じLive系WAV。FX込みのbusも選択可能 |
| OVERDUB IN / SRC | 条件の合うSamplerループに入力を足す | 検証・ミックス後`RECORDINGS/Dub-NNN.wav`。任意のループへの無条件重ね録りではない |

![REC SOURCEにInsertとトラック16を表示](manual/sampler-rec-source.png)

### 外部Inputを録音する

![SAMPLER + SHIFT。Top5 REC INPUT、Top6 PREVIEW、Top7 REC SOURCE。](manual/sampler-record.png)

1. 外部音源のLINE OUTをMK3のLINE INへ接続。最初はROUTINGの`MONITOR`をOFF、外部音源側を低めの音量にします。
2. <strong>録音を入れたいTrack</strong>をA–Hで選びます。KitならSAMPLINGでSELECT+Padを使い、録音先padも指定します。
3. **RECORDINGのTop6 REC INPUT**、または<strong>SAMPLING + SHIFT + Top5「REC INPUT」</strong>で外部入力を録音します。
4. 音を鳴らします。再生中で`REC MODE`の量子化がONなら次小節まで`ARMED`。<strong>Transport停止中なら量子化設定ONでも即時録音</strong>です。
5. <strong>SHIFT+Top5「STOP RECORD」</strong>で止めます。`STOPPING`中は保存処理の完了を待ちます。物理STOPはTransport停止で、通常の自由録音が終わるとは限りません。
6. 完了後、<strong>SHIFT+Top6「PREVIEW」</strong>でCue試聴。パッド／Stepで鳴らすとTrim等も適用されます。最後に<strong>SHIFT+FILE</strong>で割当を含むProjectを保存します。

本機では<strong>録音ボタンを押した時点のTrack・Pattern・Kit pad・source・量子化設定を固定</strong>します。録音中に別Trackを選んでも、そのTrackへ勝手に割り当てません。ただし元の対象を編集して整合しなくなった場合などはWAV保存だけになり、自動割当は拒否されることがあります。下部の録音先・source表示と完了メッセージを見ます。

`REC SOURCE`でInputを選んだ場合、音声源は同じInputでもハイライトはREC SOURCE側です。これは操作の開始元を示します。`BAR / FREE`は<strong>録音開始時の同期状態</strong>で、停止量子化の全挙動を示す表示ではありません。

### Main/Cue、Track、Groupを録音する

1. **PERFORM → SHIFT+Top8 LIVE TOOLS → Top5 RECORDING**、または **CHANNEL → ROUTING → Top5 RECORDING** を開きます。
2. K1 **RECORD BUS** でMain、Input、Cue、TrackのDry／Insert／Fader、Returns、Perform、Groupから録音源を選びます。K2でモニター音量、Top1でモニターのオン／オフ、K4またはパッドで割当先Trackを選びます。
3. **Top6 REC INPUT** は外部入力、**Top7 REC SOURCE** はRECORD BUSを録ります。Top2で即時／次小節を選べます。停止は **STOP RECORD** です。
4. 再生中に一定の長さを録音するにはK3またはTop3で1～4小節を選び、**Top8 RESAMPLE** を押します。CANCELで既存の割当を保持します。Top4でLOOPERに進めます。

音声録音とArrangement takeは同時に開始できません。録音中は録音源や小節数を変更できません。FILESの一覧更新は録音等のファイル要求とは分けて扱います。録音の開始・終了は状態表示で確認します。

### CAPTUREでさかのぼる

1. RECORDINGのK1 **RECORD BUS** を設定します。変更すると4秒間の履歴が消えます。
2. 数秒演奏し、割当先Trackまたは選択中のKit padを指定し、**Top5 CAPTURE AUDIO** を押します。
3. 保存／割当のメッセージを待ち、SAMPLINGで試聴します。Mainの1秒Performance FX履歴とは別です。

CaptureとOverdubも要求時の対象を固定します。対象の内容を後から編集して整合しなくなった場合は、別のTrackへ割り当てず処理を拒否します。完了メッセージを確認してください。

### 条件付きOverdub

1. まず1–4小節ちょうどの通常Sampler素材を用意します。<strong>SAMPLING + Top8「LOOP TAKE」</strong>は、確認後にその素材に合うStep構成を作る補助操作です。表示を読んで4-Dを押し込んで確定します。Kitは対象外。
LOOP TAKEは素材のrootに合わせたTrackと基準Stepを用意します。通常の速度で小節全体を再生できるか試聴してからOverdubへ進みます。

2. 対象は再生中のSampler Clip。素材は同サンプルレート、全範囲、速度1、Forward、One Shot、Sliceなし、Reverseなし。Step1だけを根音・確率100%で鳴らし、長さは小節数×16。Pitch変換やArp等の条件も制限されます。
3. ROUTINGでInput、または<strong>録音先を含まない別Track／Group</strong>をsourceに選びます。Main/Cue/Returns/Performを選んでもOverdubではInputへ置き換えられます。自分自身を録って増幅する経路は拒否します。
4. 再生中に<strong>Top6「OVERDUB IN」または「OVERDUB SRC」</strong>。source確認→小節録音→ミックス・検証→割当を待ちます。
5. うまくいかなければ、元の素材が残っていることを確認。`Overdub: 1-4 bar take / Input or other track/group`は総合的な拒否表示で、個別原因をまだ説明しません。

wet Resampleが使えることと、任意のFX付きループを自由にOverdubできることは同じではありません。迷ったら新しいTrackへRESAMPLEし、素材を比較してから構成を変えます。


---

## 6. ClipからScene、Sceneから1曲へ

### 別パターンを作る

![CLIP](manual/clip.png)

1. <strong>PATTERN</strong>でCLIPへ。4-DまたはSELECT+Padでコピー元の編集Patternを選び、<strong>Top5「COPY」</strong>。
2. SELECT+Padで別Patternを選び、<strong>Top6「PASTE」</strong>。Patternコピーは複数Trackのフレーズ・ロック・automation・起動時PRESET参照を含みます。音色の装着状態、ミキサー、insert FX、MIDI設定は永続Track側に残り、貼付けやそのUndoで巻き戻りません。
3. STEPへ戻りハットの密度やベースを変えます。
4. CLIPへ戻り、目的のTrackを選んでPadを押すか<strong>Top7「LAUNCH」</strong>。`NEXT`等の待機と、実際の再生Patternを区別します。<strong>SHIFT+Top7「LAUNCH NOW」</strong>は即時切替。
5. <strong>Top8「STOP」</strong>は選択TrackのClip停止。TransportのSTOPとは別です。

KitのPatternコピーは全16 Padの列も含みます。CLIPのSHIFT側「DOUBLE TRACK」は選択Trackを、SHIFT＋DUPLICATEはPattern全体を倍化し、Kitの打点も同じ長さだけ繰り返します。空きPatternの自動選択はKitの打点やautomationも使用中として扱います。

### フレーズを速く増やす

<strong>CLIPでSHIFT+K8 COPY SCOPE</strong>を **TRACK ONLY** にしてからTop5 COPY。別Patternを選んでTop6 PASTEすると、コピー元と同じTrack番号のフレーズだけを貼ります。locks、automation、Kitの全Pad列を含み、他Trackと永続Track設定は保持します。ALLへ戻すと従来の全Patternコピーです。

<strong>SHIFT+Top6 DUP + VAR</strong>ではK1で **THIN／TRANSPOSE／DROP TRACK**、K2で密度0–100%／±1–12半音／消すTrackを選び、Top1 APPLY。編集中Patternから次の空きPatternへ複製し、元は変えません。THINは同じproject seedと指定なら同じ結果。TRANSPOSEは既存のスケール吸着を通します。DROP TRACKは音源を残してフレーズを空にします。空きがなければ理由を表示し、作成全体を1回のUNDOで戻せます。

![複製＋変形](manual/clip-variation.png)

<strong>VARIATION → Top4</strong>を順に押すと **LANES → ARP → HARMONY**。HARMONYではK1 SOURCE TRACK、K2 TARGET TRACK、K3 MODEを選び、<strong>Top5 GENERATE</strong>。BASSは和音Stepの位置に対象Trackのオクターブのルート、ARPはコードトーンを16分で巡回する通常Stepを書きます。対象フレーズの置換は1回のUNDO。素材に保存された和音Stepがなければ拒否します。同じTrack同士やKit／AUDIOは使えません。

![HARMONY](manual/GENERATE-page-5.png)

<strong>VARIATION → Top3 GROOVE → SHIFT+Top6 APPLY ALL</strong>で、EXTRACT済みのGroove（なければ表示中TrackのGroove）を16Trackへ一括適用し、1回のUNDOで戻します。現行のGrooveは永続Track設定のため、他Patternの同じTrackにも効きます。名前付きGrooveライブラリはありません。

### Clip Followを設定する

![CLIP FOLLOW EDIT](manual/clip-follow.png)

<strong>PATTERN → Top1「FOLLOW EDIT」</strong>。K1 `ACTION`はOff / Stop / Next / Target / Random、K2 `LOOPS`は1–64、K3 `TARGET`は1–16、K4 `CHANCE`は0–100%。K5 `PRESET`でNONE／1–256を選びます。NONEは現在の音色を維持し、番号を指定するとクリップ起動時にそのpool値をコピーします。起動後のpool編集は装着先へ波及せず、STOPでは再装着しません。空き枠・素材欠落の場合は起動を保留します。Top1 `DONE FOLLOW`で戻ります。

例: Pattern1を2周したらPattern2へ進めるには、ACTION=Target、LOOPS=2、TARGET=2、CHANCE=100%。Pattern2側にも設定すれば循環できます。手動launchやSongとの優先関係があるため、最初はSongをOFFにして単独で確認します。

### 画面で編集と再生を見分ける

CLIP左は<strong>選択TrackのPattern一覧</strong>。下端の短い棒は打点密度です。右の **PLAYING PATTERN** と **EDITING PATTERN** が違えば **NOT PLAYING** が出ます。FOLLOWは編集中Patternの設定です。SCENE左の **LIVE** と選択Sceneも別で、右は **TRACK → PATTERN** の対応表。琥珀の下線はlaunchで割当が変わるTrackを示します。

**複数トラックをまとめて編集する** — PATTERN（CLIP）で **SHIFT＋Top2 BLOCK EDIT** を開きます。K1～K4で先頭トラック、トラック数、先頭ステップ、ステップ数を指定します。K8でCOPYまたはMOVEを選び、K5～K7で編集先のPattern、先頭トラック、先頭ステップを指定します。MOVEは別のPatternへの移動も1回で確定します。CLEARは元の範囲を消します。Top1 APPLYで確定、Top2 CANCELで取消、確定後は1回のUNDOで全体を戻せます。コピーと移動は同一Pattern内の重なる範囲にも使えます。重なるセルには移動元の内容が残り、必要に応じて編集先の長さが延びます。ノート・コード・ステップロックとKitの全パッドの打点が対象です。コピー先の長さは必要に応じて伸びます。

左右の図で、適用前のコピー元とコピー先を見比べられます。上段はパターン番号、トラック範囲、ステップ範囲です。点灯したセルはイベントを表します。選択が16ステップを超えると図には先頭16ステップが表示され、上段には全範囲が残ります。CLEAR では左の範囲だけが対象です。

![複数トラックのブロック編集](manual/clip-block.png)

### Sceneを保存する

![SCENE](manual/scene.png)

**Top4 GLIDE** で手動のScene切り替えにかける時間を選びます。オフ、1/4拍、1拍、4拍の順に変わり、SHIFTを押しながら操作すると逆順です。120 BPMなら1/4拍は125 msです。量子化中は予約したSceneが始まる時点から移行します。

再生を続ける楽器Trackでは、現在のレベル、パン、フィルター、センドなどが新しいパターンの値へ移ります。停止中から入るTrackはフェードインします。停止するTrackは通常のリリースに従います。音源の切り替え、Audio Track、Chainの自動進行、Songの再生には適用しません。設定はプロジェクト読み込み時にオフへ戻ります。**Top8 PEAKS** で全Trackのメーターに直接移動できます。

1. イントロ用に各TrackのClipを起動／停止し、切替が実際に反映されるまで待ちます。
2. <strong>SCENE</strong>でK6 `STORE SLOT`を1にし、<strong>Top5「STORE SCENE」</strong>。または<strong>SELECT+Pad1</strong>でそのslotへ直接保存。
3. ベース・ハットを加えた構成を作り、slot2へ保存。
4. SCENEのPad1／Pad2で切り替えます。Top2 `QUANTIZED / IMMEDIATE`が切替タイミングです。
5. SHIFT+Scene PadでChainに追加し、Top1 `FOLLOW`で自動進行。物理FOLLOWボタンは画面追従なので区別します。

<strong>SHIFT+Top5 DUP SCENE</strong>は、選択中Sceneを空きslotへ複製します。K1 DEST SCENEを選びTop1 APPLY。複製だけではlaunchせず、1回のUNDOで戻せます。現在LIVE／待機中／Song・Chain参照中／設定入りのslotは拒否します。保存済みflagがないため、初期値と同じSceneを意図的に保存したかは識別できません。

![Scene複製](manual/scene-duplicate.png)

**Grooveを別の曲で使う** — VARIATION → Top3 GROOVE → Top5 EXTRACTで、演奏のタイミングと強弱を16セルに抽出します。**SHIFT＋Top5 SAVE GROOVE** で `GROOVES/Groove-001.grv` のような空き番号のファイルに保存します。別の曲でFILESからそのファイルをOPENし、Top6 PASTEで選択中トラック、SHIFT＋Top6 APPLY ALLで全トラックに適用します。OPENの時点では曲は変わりません。

### Scene Morph

![Scene Morph](manual/scene-morph.png)

1. 移動先の音色とミックスを作り、SCENEで **SHIFT + Top6** を押します。K1で保存先のSceneを選びます。
2. Top4 NONEで全選択を解除し、パッドで対象トラックを選びます。Top3 ALLは全選択です。Top5 STOREでそのSceneの音色とミックスの保存内容を置き換えます。SAVEDは保存済みのトラックです。曲も保存してください。
3. 音色やレベルを変更してから同じ画面を開きます。ストリップ左端が開始値、右端が保存値です。指を離すとその位置を保持します。K2で1〜16小節を選び、Top6 RUNで自動遷移します。
4. Top2 AUTOをオンにし、Top1 SCENESで戻ると、手動でSceneを起動した時点で遷移が始まります。QUANTIZEDなら切り替えの境界まで待ちます。

Top7 BYPASSで元の設定に戻ります。SHIFT + Top5で選択したSceneの音色とミックスの保存内容を消去します。クリップ配置は変わりません。EVENTSで保存と消去を取り消せます。

### 手で並べてSongを作る

K1でセクションを選び、K4 MOVE TOを回すとその位置へ移動します。SHIFT＋Top6 DUP SECTIONは選んだ区間を直後に複製します。実演から記録した区間の長さ・Mute・再始動情報も引き継ぎます。再生中にK2 LOOPやK3 ENABLEを変えてもセクションの先頭へ戻りません。LOOPをOFFにすると現在の周回で終了し、最後のセクションが終わる前にONに戻すと次の周回へ進みます。

空のSONGで<strong>Top6 SKELETON</strong>を1回押すと、Scene1–5を参照する **4／8／8／8／4小節**の5セクションを置き、LOOPをONにします。Scene・小節数・移調は既存ノブで編集できます。3種類のSceneを使う場合は参照を差し替えます。既存セクションがある場合は上書きせず拒否し、骨格全体を1回のUNDOで戻せます。

![Song骨格](manual/song-skeleton.png)

SONGのタイトルは常にSONG。Chainだけを覗いている場合は **CHAIN PREVIEW**、演奏を記録した区間は **SNAPSHOT (FROZEN CLIPS)** と表示し、右の表はSceneと同じTrack→Patternの読み方です。タイムライン下の長さは拍数、右のBARSは小節数です。

![SONG](manual/song.png)

<strong>ARRANGER → SONG</strong>。Top7 `ADD`、Top8 `DELETE` → Top1 CONFIRMで最大32セクション。K1 `SECTION`、K2 `LOOP`、K3 `ENABLE`、K5 `SCENE`、K6 `BARS`、K7 `REPEATS`、K8 `TRANSPOSE`を使います。例としてScene1を4小節、Scene2を8小節、Scene1を4小節にします。<strong>K3 `ENABLE`をONにし、STOP → PLAYで曲として再生</strong>します。K2 `LOOP`で曲全体を繰り返すか選びます。

Chainから取り込む場合は空のSongで<strong>SHIFT+Top7「IMPORT」→ Top1 CONFIRM／4-D押込み</strong>。既存Songを消すSHIFT+Top8 `CLEAR` → Top1 CONFIRMも二段階です。パッドはセクションのMute編集で、Scene launchではありません。

SCENEの予告には、次に開始・停止・Pattern変更するTrackの数が出ます。予約したSceneのパッドを小節境界の前にもう一度押すと予約を取り消せます。個別のClipを起動・停止すると、その操作がScene予約に優先します。手動Sceneが実際に起動するとFOLLOWがオフになります。予約を取り消すと、Chainはそれまでの位置と小節数から進み続けます。

SONGの一箇所だけフレーズを変えるには、K1で区間を選び、対象Trackを選んで **SHIFT + Top5 EDIT UNIQUE** を押します。独立したコピーがSTEPで開き、同じSceneを使う別の区間では元のフレーズが鳴ります。EVENTSを一度押すと共有状態に戻ります。

### 実演をArrangementへ記録する

![REC ARRANGE開始後のSONG](manual/song-take.png)

1. ノート録音と音声録音を終えます。演奏は続けられます。
2. <strong>ARRANGER → Top5 REC ARRANGE</strong>。再生中は次小節頭で記録を始め、停止中はこの操作で再生も始まります。
3. <strong>SCENE</strong>や<strong>PATTERN</strong>へ移って演奏します。Clip／Scene切替、停止、Mute、Followによる構成変化を記録します。
4. <strong>ARRANGERへ戻る → Top5「END TAKE」</strong>。次の小節境界まで待ち、`Arrangement stored / one Undo restores previous Song`を確認。
5. <strong>PLAY</strong>で先頭から聴き直し、<strong>SHIFT+FILE</strong>でディスクへ保存。取り消すなら記録中のTop6 `CANCEL TAKE`。完了後はEVENTSで前のSongへ戻せます。

RECORDINGでFILEを押すと録音フォルダーが開きます。LOOPERとTIMELINEでは、素材が割り当てられていればそのファイルを選択して開きます。PAGE LEFTで元の録音画面とTrackに戻ります。

演奏を続ける場合は **SHIFT + Top5 KEEP TAKE** を押します。次の小節頭でSongを確定し、K3 ENABLEをオフにしたまま現在のClipが鳴り続けます。記録した構成を聴き直すときはENABLEをオンにします。

記録後はセクションのK5/K6/K7が<strong>TRACK / TICKS / PATTERN</strong>になります。960 ticks＝4分音符、4/4の1小節は3840 ticks。混在Clipの位相と再始動情報を保持しますが、<strong>選択セクションからの途中再生・捕捉位相へのSPP/Continueは未対応</strong>です。これは音声ファイルの録音ではなく、ノブ操作すべてを録る機能でもありません。32区間を超えるtakeは失敗として元のSongを保持します。


---

## 7. ミックス、Automation、演奏効果

![MIXER](manual/mixer.png)

**Top1 SIGNAL** では、選択Trackの信号経路、短時間のピーク値（Peak）、記録した最大値（MAX）を確認できます。Top5はFREEZE／UNFREEZE、Top6は[TWIN](twin.md)です。

![MIXER PEAKS](manual/peaks.png)

**Top2 PEAKS** では、右画面の上段にTrack 1〜8、下段に9〜16を表示します。バーは現在のレベル、数字は最大値（dBFS）です。0 dBFS以上には下線が付きます。左画面には引き続き選択中の8本が表示されます。

- Top5 **LOUDEST** で、最大値が最も高いTrackにバンクをまたいで移動します。同値なら番号の小さいTrackを選びます。
- Top6 **CLEAR PK** で全16本の最大値を消去します。無音で記録がないときは両ボタンが無効になります。再生中は次のメーター更新から再び記録します。
- 最大値は他のページでも受信したメーター値から記録し、プロジェクトの読み込みでリセットします。どちらの画面でもTop7はPAT NEXTです。

![MIXER MASTER](manual/master.png)

**Top3 MASTER** でメイン出力の左右のRMS（dBFS）とステレオ相関（CORR）を確認します。+1は同相、−1は逆相です。片側が無音のときは「--」です。負の相関が続く場合はモノラル再生で音が薄くならないか確認してください。

下段はフェーダー後の信号が0 dBFSに達したTrack番号を新しい順に8件表示します。連続超過は1件として扱います。Top5 **LAST CLIP** で直近のTrackを選び、Top6 **CLEAR PK** で履歴と全Trackの最大値を消去します。メーターは約20 Hzで更新されます。Trackが過大でも、マスター出力がクリップするとは限りません。

メーター本体の色はトラックの種類を示します。ピーク保持は緑、警告域はアンバー、クリップは赤です。MONOではトラックの種類をグレーの濃淡で示します。MASTERと入力のメーターは共通色です。
![SEND FX](manual/fx.png)

**DELAY** の縦線は拍とその4分割です。明るい部分がミックスを反映した反復音の相対レベルです。**REVERB** は低域と8 kHzが60 dB減衰するまでの時間を、残響回路のフィードバックとダンピングから推定します。DAMPを上げると高域が先に減衰します。

**MASTER COMP / TRACK COMP** では検出レベルに重ねた白い線がしきい値です。下段のメーターは右端の0 dBから左へ伸び、実際のゲイン低減量を示します。右画面はメイクアップとミックスを適用する前の圧縮特性です。
![TRACK INSERTS](manual/inserts.png)

<strong>MIXER</strong>でレベル、<strong>CHANNELでFXへ</strong>移ってDelay／ReverbのSend、Master／Track Compressor、INSERTSを調整します。ラベルは選択ページで変わるため、K番号だけを暗記せず名称を見てください。FX INSERTSは2slot、Kit padやGroupにも専用編集があります。任意の配線を自由に作るFXグラフではありません。

<strong>MIXER → SIGNAL → Top5「FREEZE」</strong>は選択Trackを音声素材化して負荷を下げる操作です。`UNFREEZE`やUndoで元の音源へ戻せます。実行中の画面を見て完了を待ち、元の楽器と同じ音・長さになるか試聴します。

![AUTOMATION](manual/automation.png)
![MACRO MAP](manual/macro-map.png)

**ROUTES** ではLFOの1周期でカットオフが動く範囲を確認できます。帯はパッドの押し込みによる変化幅です。**MACRO MAP** は選択した経路の入力と変換後の値を示します。BYPASS中もカーブを確認できます。

| 目的 | 手順 |
|---|---|
| Cutoffを周期的に動かす | AUTO → Top2 `AUTOMATION`。K1 LANE、K2 TARGET、K3 CELL、K4 VALUE、K5 LENGTH、K6 MODE、K7 ENABLED。PadでCell選択、Top5/6で16セルページ移動 |
| 1ノブで複数対象を動かす | AUTO → Top3 `MACRO MAP`。MACRO／ROUTE／TARGET／LOW／HIGH／MODE／ALL TRACKS／ENABLEDを設定。MACROボタンで8ノブ演奏 |
| 2つの音色状態を往復 | PERFORM → Top5 `STORE A`、音色を変えてSHIFT+Top6 `STORE B`。Smart StripかA/B MORPHを操作。STOREは永続基底値を捕捉し、Lock等の一時状態は含めない |
| 一時的に全Trackを変える | PERFORM → `CONTROL ALL`。4-Dで対象選択、Stripで相対変化、4-D押下で中心へ |
| 手の動きをループ | PERFORM → Top3 `GESTURE` → RECORD →ノブ操作→ END RECORD → PLAY LOOP。最大128点 |
| 演奏FX | PERFORM → Top7 `LIVE FX`。パッドの画面表示に対応したFXを保持。SHIFT併用はLatch。TRIGGER NOW/BEAT/BAR、RELEASE TAIL/DRYを選べる |

![A/B MORPH](manual/perform.png)
![MACROS](manual/macros.png)
### LIVE FX のタイミング

**PERFORM → Top7 LIVE FX** で再生を始め、パッド3の FILTER を押し続けます。K1 で効果の深さを調節します。**SHIFT + Top3** で次に押すエフェクトの開始位置を選びます。

| TRIGGER | 音に反映されるタイミング |
|---|---|
| NOW | 押した直後 |
| NEXT BEAT | 次の拍の頭 |
| NEXT BAR | 次の小節の頭 |

停止中はどの設定でもすぐに反映されます。再生中に **NEXT BAR** で別のパッドを押すと、右画面の **ACTIVE** に現在のFX、**QUEUED** に次のFXと残り拍数を表示します。緑は適用中、橙は予約中です。予約中に開始設定を変えても、その予約の開始位置は変わりません。

**開始前に離すと予約が取り消されます。** 先に手を離したい場合は SHIFT を押しながらFXパッドを押して固定します。SHIFT + Top4 の TAIL／DRY はディレイやリバーブを離した後の余韻を切り替えます。

![FILTER 適用中に次の小節から GATER を予約](manual/live-fx-queued.png)

K4 **SONG FX TYPE** と K5 **SONG FX AMT** はソングに保存する設定です。ラッチしたエフェクトは、別画面の編集やMixer Peekの間もかかり続けます。解除するときはLIVE FXに戻り、SHIFTを押しながら同じエフェクトのパッドを押します。

左の図は実機と同じ並びで、左下がパッド1です。1は REPEAT、2は FILL、14・15・16は両バンクともモーフの A・中間・B です。バンク2の3・4は PITCH DIVE・PITCH RISE です。

![LIVE FX](manual/live-fx.png)
![GESTURE](manual/gesture.png)

**再生中にミックスを戻す** — PERFORM → SHIFT+Top8 LIVE TOOLS で、SHIFT+Top5 `STORE MIX` を押します。ミックスを変えた後、同じ画面の SHIFT+Top6 `RECALL MIX` で再生を続けたまま呼び戻せます。EVENTS を1回押すと呼び出し直前に戻ります。

保存するのは、16トラックの音量、パン、ディレイとリバーブへのセンド、グローバルのミュートとソロ、8個のマクロの値と有効状態です。ミキサーのモーフ A/B の値も戻すため、保存時と同じモーフセットで呼び出してください。ノート、音色、パターン別のミュート、オートメーションはそのままです。保存枠は一つで、再度保存すると上書きされます。プロジェクトの読み込みや電源オフで消えます。

再生中に録音を開始し忘れたときは、**PERFORM → Top3 GESTURE → SHIFT + Top6 RECALL NOTES** で直前の演奏を取り込めます。対象は各トラックの直近32ステップ以内、全体で最新128件のノートとキットの打音です。ノートの強さと長さを保持し、押したままの音は取り込み時点までの長さになります。ゲートの上限は4ステップで、同じステップの和音はゲートを共有します。取り込んだ演奏は履歴から消えます。

音色の最終値は概ね <strong>基底→Morph→Automation→Gesture→Macro→Lock→Control All→平滑化／Modulation</strong>の順で決まります。ノブの基底を変えてもLockやMacroが上書きしていると、その瞬間の音は変わらないことがあります。`RESET LIVE`はMorph・Macro・Control All・一時FXを解除し、Gestureの録音と再生を停止します。StepのAutomationとLockは残ります。外部MIDI音源には解除後のCC値が送られます。

WAVETABLEでは **MODULATION → Top3 MACRO MAP** を開き、K3で POSITION、WARP AMT、PM AMT、DETUNE のいずれかを選びます。SHIFT＋K3で変調元を選び、ルートと親マクロを有効にします。固定スキャンLFOは変調後のPOSITIONに加算されます。UNISONの声数はSYNTHで設定します。

**SYNTH → Top4 DETAILS → K8 TABLE** で次の発音に使うテーブルを選べます。AKWFは従来の128波形、REEDとPRISMは位相をそろえたフレーム間をPOSITIONでモーフします。手持ちの波形はPCのコンバータで `python3 tools/wavetable.py input.wav table.wav --cycle 256` のように変換します。`--cycle` には入力波形の1周期のサンプル数を指定してください。変換したWAVをブラウザーからWAVETABLEトラックに割り当てると、K8に資産番号が表示されます。

#### TWIN：重い音源を準備済みのサンプル版へ切り替える

**MIXER → SIGNAL → Top6 TWIN** は、未準備なら自動取り込みを始めます。先に
**SHIFT＋Top6 TWIN** で範囲を設定できます。K1 LOW NOTE／K2 HIGH NOTE／
K3 INTERVAL（半音）／K4 VELOCITY／K5 HOLD MS／K6 LIMIT MSです。
最大16音・ベロシティ1層。設定画面の音数が上限を超えるとPREPAREできません。
再生中は次小節頭で対象Trackだけを一時的に演奏から外します。他のTrackは演奏を続け、取り込み音はMain／Cueへ出ません。準備後に対象Trackは自動で復帰します。Top1 CANCELまたはSTOPで取り消すと元の割当を保持します。

**TWIN READY** のTrackでTop6を1回押すと、再生を続けたまま次小節で
**TWIN ACTIVE**（Sampler版）へ切り替わります。同じTop6をもう1回押すと
次小節でシンセ版へ戻ります。停止中は直ちに切替。Top6 LEDはREADYで弱い点灯、
ACTIVEで強い点灯、予約中は速い点滅。音源を編集すると **TWIN STALE** と遅い点滅に
なり、Top6で再準備します。FREEZEはフレーズそのものの録音、TWINは各音高を
別々に収録した鍵盤用楽器です。PAT NEXTはTop7で直接操作できます。

曲をSAVEすると対と素材参照が残ります。素材を移動するときはCOLLECTも使ってください。
ACTIVE中に通常のSAVE PRESET ASを使えば、サンプル版だけを名前付きPresetとして
保存できます。そのPresetを選んでCOLLECTするとWAVも持ち出せます。
サステインloopは自動生成せず、長い音はLIMITまでの長さです。初回準備にはPool2枠と
素材1枠が必要です。
詳しい制約は[TWIN](twin.md)を参照してください。

### Stripで演奏する

| 物理ボタン | Stripを触っている間 | 指を離すと |
|---|---|---|
| PITCH | 現在のTrackへ中心基準の約±2半音を加算。MIDI OUTでは14-bit bend | 元の解決済みbendへ戻る |
| MOD | 内部音源はフィルタLFO深さへ加算。MIDI OUTはCC 1 | 加算を除き、CC 1は元の値へ戻る |
| NOTES | Trackのrootから2オクターブの範囲。位置を動かすと旧Note Off→新Note On。既存のscale／transposeを適用 | Note Off |
| PERFORM | 従来のMorph／演奏FX | 従来の動作 |

PITCH／MOD／NOTESはPERFORM画面以外でも使える。触り始めたTrackに対象を固定し、Track／Pattern切替、モード切替、STOP、Panic、入力切断時の解放を処理する。DSPキューが満杯なら解放要求を保持して再送する。NOTESの入力識別子は外部MIDI入力・物理パッドと分けた。

Stripの値は保存されるパラメータbaseやUndo履歴を書き換えない。NOTESはNote録音経路を使用する。MODの動き自体を新しいオートメーションレーンへ録音する機能は追加していない。外部音源のbend幅は外部音源側の設定にも依存する。MODが聞こえるかはCutoff、LFO Rate、音源の発音状態に依存する。

#### シンセ編集とTop／ノブの使い分け

PROJECT → RECALL POOL では読み込み前にスロットの音色が持つルートを確認できます。SYNTH 画面で PLUG-IN ボタンを長押しすると、**SOUND MOD ROUTES** に音色のルート数と各ソース・対象が適用順に表示されます。音色を保存すると割り当ても保存されます。プロジェクトの MACR は音色のルートの後に適用されます。LAYER 内の子音色では割り当てを保持し、単独で載せたときに有効になります。

左LCDにはK1〜K4とK5〜K8を2列で表示します。ノブを1本タッチするか回すと、そのパラメータ名と値が大きく表示されます。横線上の縦の印が現在値です。DEFAULTが表示されている項目は、そのノブに触れたままERASEを押すと印の位置の初期値に戻ります。複数のノブを操作すると一覧で対象の行が点灯します。右LCDは宣言に応じた実PCM、FFT、倍音、scan位置、またはTONE／ADSRの模型を表示します。模型と実測の違いはcaptionで読みます。MIDI OUTはMIDIの経路と外部制御の編集を維持します。

![FM編集](manual/synth-fm.png)
![Tone編集](manual/synth-tone.png)
![ADSR編集](manual/synth-adsr.png)

エンベロープの図はサステイン部分を300 msで表示します。ノブに触れると対応する区間を強調します。無音時のPLAITSでは前後のモデルと発音コスト、WEST COASTではウェーブフォルダーの入出力特性とLPGの減衰、ドラムでは各ステップのベロシティに対するアクセントの強さを確認できます。空のドラムパターンでは弱打から強打までの変化を表示します。
![Fold編集](manual/synth-folder.png)

ACID BASSのENVELOPEは、通常音とアクセントでフィルターの開き方がどう変わるかを最初の500 msで比較します。TAPE / MICROでは上段の帯が読み出し範囲、下段の2本の曲線が各読み出しヘッドの重みです。K3で位置、K4で重なり方を調整できます。

| Top | 割当と使い分け |
|---|---|
| 1 | GENERATOR。MIDI OUTはMIDI OUT、Drum KitはKIT |
| 2 | TONE。Filter／Drive／Sends／Level／Pan／LFOの共通編集 |
| 3 | 編集可能ならENVELOPE／LPG／FOLD / LPG。固定カーブはFIXED ENV。対応のない音源は空欄・無効。Sampler／KitはTRIMへ直接移動 |
| 4 | VA DUAL／FM 6／ADDITIVEはDETAILS。Creative音源はENGINE LAB、TEXTUREはINPUT / QUALITY、CHIMERAはVOICE |
| 5 | ENGINE選択。Family／Engine等の専用ノブに切替 |
| 6 | MODULATION。全音源共通。Sampler編集は物理SAMPLINGから |
| 7 | 空きslotではSTORE POOL。PROJECT K4 POOL SLOTで登録先を選ぶ |
| 8 | 登録枠がある場合だけRECALL POOL。ENGINE選択中はBACK。SHIFT+Top4はMIDI OUTのWAVE PROFILE |

Creative音源のENGINE LABでは、Shift＋ノブ7で音名を選び、Shift＋ノブ8でその音のチューニングをセント単位で調整します。

**Top4 DETAILS** を繰り返し押すと、VA DUALはOSC / PWM → FILTER → PITCH / MOD、FM 6はOP LEVEL → OP DETUNE → ALGORITHM、ADDITIVEは倍音1〜8 → 9〜16の順に切り替わります。FM 6の各OPページではK1〜K6がOP 6〜1に対応します。WAVETABLEのGENERATOR K6〜K8はDECAY／SUSTAIN／BRIGHTNESS、GRANULARはJITTER／FREEZE／PITCH OFFSETです。SOUNDFONTのGENERATOR K5はVELOCITYです。FM 6のALGORITHM／FEEDBACKを最小にするとPATCHと表示され、音色に保存された値を使います。ACID BASSのK1 CUTOFFは音源内のフィルター、K6 TRACK CUTOFFはトラックのフィルターです。

Layerでは左Top1 LAYER／Top2 TONE、LAYER面の左Top3 USE CHILD／Top4 REMOVE（ページ選択の無い左枠を使う例外）。削除はTop1確認／Top2取消。ENGINEのTop5 DEFAULT SOUNDで既定音色を装着し、4-D押下は音色一覧へ降ります。ノブ回転だけでは装着しません。

装着できないLayerの理由を演奏画面右ヘッダーに表示します。`LAYER REFUSED`と、その下の予算・素材などの理由を確認してください。部分的に鳴らすために受付条件を緩める動作はありません。

音源別の操作名と有効状態は[生成したSynth操作表](manual/synth-control-audit.tsv)を参照してください。Kit以外の内部音源はSHIFT+Top8でBAKE PRESETへ進みます。

#### ルーパーとSongのAUDIOトラック

![LOOPER](manual/looper.png)

![AUDIOタイムライン](manual/audio-timeline.png)

**PERFORM → Top8 LOOPER → Top5 RECORD** で録音します。必要に応じて未使用Trackに空きオーディオレーンを割り当て、停止中は再生を始めます。再入時は前回のLooper Trackとその設定を引き継ぎます。初期値を変える場合はK2 INPUT、K3 LENGTH、K4 BARSを録音前に設定します。

LOOPERの **Top2 TIMELINE** で線形音声の配置を開きます。必要なら空きTrackを選んで **Top2 CREATE AUDIO** を押します。Songを有効にして再生し、**Top5 RECORD → 再押下** で小節単位のパンチイン／アウトを行います。


---

## 8. 保存して再開する／PCへ持ち出す

### 通常保存・SAVE AS・再開

![PROJECT](manual/project.png)
![曲名入力](manual/save-as.png)

1. 音声録音をSTOP RECORDで終え、ファイル処理完了を待ちます。**FILE → Top1 SAVE**または**SHIFT+FILE**。
2. 新規曲の初回SAVEは命名画面を開きます。既存曲を別名に分けるときは**Top4 SAVE AS**。
3. **K1 CURSOR**で文字位置、**K2 CHARACTER**または4-D回転で文字。Top5 INSERT、Top6 ERASE、Top7 LEFT、Top8 RIGHTで編集します。
4. **Top1 APPLY**または4-D押下で保存、Top2 CANCELで中止。ソング用の`.mgxs`を自動補完します（入力したMGX家族の拡張子も置き換えます）。SAVE ASで既存名を指定しても上書きしないので、別名を入力します。
5. 完了後のSAVEはその曲自身を更新します。**Top2 OPEN / Top6 FILES**で現在曲のフォルダーを開き、FILESで別の曲をOPENすると、以後のSAVE先もその曲になります。大文字・大小混在のMGX/MGK/MGPも扱います。
6. 保存・読込み成功後、起動曲を`GROOVE/CURRENT.TXT`に記憶します。起動時の参照が無効・欠落なら`FACTORY/DEMOS/Startup.mgxs`を試します。再起動後に曲名・音符・音色・Song・素材を確認します。Undoや演奏中の一時状態は再開対象ではありません。

PROJECTのTopは **SAVE / OPEN / NEW / SAVE AS / COLLECT / FILES / UNDO / REDO**。素材番号は**K1 ASSET**。MGX家族の内部形式はMGXCです。`.mgx`／`.mgxs`／`.mgxk`／`.mgxp`はすべて読込み対象で、名前と中身が違っても内部種別で開きます。通常SAVEは既存の名前を維持し、SAVE ASで標準拡張子に揃います。通常保存は履歴バックアップを作らず、検証した`.tmp`から切り替えます。OPENは元ファイルが使えないときだけ同名`.tmp`も調べ、復旧時は`Recovered .tmp`を表示します。破損した元ファイルとtmpが残ってSAVEを拒否された場合は、OPENで復旧して別名SAVEしてください。過去の`.bak`／番号付き世代は読みません。書込み中の電源断に対する保証はありません。保存失敗・同期警告を成功と扱わず、完了を待ちます。

### 自動保存した曲を復旧する

Undo履歴に残る編集（Undo・Redoを含む）から30秒経つと、再生・録音・ファイル処理の停止中に自動保存します。前回の保存試行からは60秒以上空けます。全曲で共有する復旧用の2世代は `GROOVE/AUTO_A.RSC` と `GROOVE/AUTO_B.RSC` に交互に保存され、手動保存した曲や起動曲の指定は変わりません。

1. 現在の曲に残したい変更があれば、先に通常のSAVEで保存します。
2. 停止中に **FILE → SHIFT + Top2 RECOVER** を押します。**Top1 CONFIRM** で現在の曲を置き換え、**Top2 CANCEL** で中止します。最新の自動保存を開けない場合はもう一方を試し、両方とも開けない場合は現在の曲を維持します。
3. 復旧した曲は未命名です。**SAVE** を押し、新しい名前で保存してください。

### 素材ごと持ち出す：COLLECT

1. **FILE → Top7 PROJECT → Top5 COLLECT**。FILESのTop7 PROJECTからも同じ画面へ戻れます。
2. 完了表示の`<曲名>-Export/`を確認します。中に`project.mgxs`と`assets/`が入ります。
3. 録音・保存を終了して電源を切り、SDのDATAから**フォルダー全体**をPCへコピーします。Projectだけでは参照WAVは付いてきません。
4. コピー先のProjectを同じ版のDesktop backendなどで開き、素材欠落がないか確認します。

COLLECTは元曲の通常SAVE先を変えません。音声ミックスダウンでもありません。

### Kit / Presetを使い回す

| 操作 | 実際の手順／保存先 |
|---|---|
| Kit／Presetの通常保存 | SELECT＋4-D押下、または音色一覧でSHIFT＋Top5 STORE FILE。FactoryはUser版へ保存 |
| 名前付き保存／別物として複製 | 音色一覧でSHIFT＋Top6 STORE AS／SHIFT＋Top7 DUPLICATE → 名前入力 → Top1 APPLY |
| 読込 | FILESで内部表示がKIT／PATCHのファイルを選択しLOAD。対象Trackを先に確認 |

保存先は単体音色が`PRESETS/<名前>.mgxp`、Kitが`KITS/<名前>.mgxk`です。名前の入力はK1でカーソル、K2または4-D回転で文字を変更し、Top5 INSERT／Top6 ERASE、Top1 APPLYで保存します。同名ファイルがある場合はTop1 OVERWRITE／Top2 CANCELで選びます。ファイル棚FILESのSHIFT+Top6はRENAMEです。プリセットをLOADしてもTrackの音量・pan・MIDI ch・root noteとフレーズは維持します。FXは通常維持し、INCLUDE FXをONで保存したPreset／KitはInsert／sendをまとめて装着します。名前入力のK4 DUPLICATEをONにすると新GUIDの別音色になります。Kitはパッド定義だけを交換し、既存のパッドStepを残します。

STORE POOL／RECALL POOLは256枠を使います。Kitのパッド定義、MIDI OUTのProgram／CC、DaisyのADSRも保持します。RECALL後の編集は装着先だけに反映し、元のpoolを変えるにはSTOREし直します。名前付き保存／装着はGUID/revの同梱定義をpoolへ登録し、同じものの再装着では枠を増やしません。サンプルが未読込みのSampler／KitはRECALLできません。ファイル棚FILESでPreset／単一Drum Kitファイルを選び、Top3 PREVIEWで選択トラックへ一時装着して試聴できます。Top3 STOP PREVIEWで元へ戻ります。WAVのCue試聴とは異なり、そのトラックの音量・FX・出力先・ミュートを使います。停止中は1音を試聴し、再生中は選択トラックのフレーズにも反映します。ファイル選択・トラック・画面の変更、編集、Transport操作、プロジェクト読込みでも解除します。試聴中に保存しても元の音色が保存され、Undo履歴やpool枠は増えません。読込み中もSTOP PREVIEWで取消できます。

トラック名は音色名と独立しています。SYNTHでSHIFT＋Top6 TRACK NAMEから編集し、空欄で音色名／楽器名へ戻せます。音色交換・SMF名取込み後も曲へ保存され、Undoできます。曲の `NEW REV` はライブラリに新版がある印、`EMBEDDED` は保存済み同梱版を使う印です。自動で新版へ変わりません。

FILESは一度に64件を表示します。4-D回転／K1 SELECT／4-D上下で移動し、選択番号と総数で現在位置を確認できます。FILESとPRESETS／KITSでは、ファイル処理中でも読み込み済みの行を移動できます。最初の一覧を読み込み中、または先に受け付けた操作が現在の選択を使う間は、PROCESSINGを表示し、移動量を合算して処理後に反映します。フォルダー走査やメモリ確保に失敗するとエラーを表示します。

### 名前変更、削除、フォルダー作成

旧形式MGXCは一覧に `UNSUPPORTED` と表示され、OPENできません。不要なら停止後、SHIFT側のDELETEを選び確認して1ファイルずつ削除します。自動削除や旧版移行は行いません。

![FILES + SHIFT](manual/browser-shift.png)
![名前入力ダイアログ](manual/folder-name.png)

1. Transport、録音、Preview、ファイルjobを止めます。
2. FILESで対象を選択し、<strong>SHIFT+Top6「RENAME」／SHIFT+Top7「DELETE」／SHIFT+Top8「NEW FOLDER」</strong>。
3. 名前入力は4-D回転で文字、K1でカーソル。4-D左は取消、押込みは適用。Top3/4 `CHAR -/+`、Top5 `INSERT`、Top6 `ERASE`、Top7/8 `LEFT/RIGHT`。Top1 `APPLY`または`DELETE`で確定、Top2 `CANCEL`で戻ります。
4. 使用中、保存済みProjectから参照されるもの、保護領域、不明な参照があるものは拒否します。フォルダー削除は空の対象のみ。拒否を「削除機能が壊れた」と判断せずstatusを読みます。

録音終了時にWAVのヘッダーとファイルサイズを確認します。録音した長さと一致しない場合は元の割り当てを維持し、一時ファイルを残します。

中断録音の`.part`はFILESで選んで<strong>SHIFT+Top5「RECOVER」</strong>。復旧可能な録音だけをWAVへ回収します。すべての破損ファイルや電源断から必ず復旧できる機能ではありません。

### 音声として渡す

Songを有効にして再生を停止し、内部クロックを選びます。PROJECT画面で **SHIFT＋Top6「SONG STEMS」** を押すと、Songを1周演奏して `RECORDINGS/Stems-001/`（以降は空き番号）に書き出します。11本のWAVはすべてステレオ16 bitで、エンジンのサンプルレート、開始位置、長さがそろいます。

- **Group1.wav～Group8.wav** には各Groupのインサートとゲインを通った音が入ります。Cueに出したGroupも対象です。DAWで分けたいパートごとにTrackをGroupへ割り当てます。
- **Direct.wav** はGroup未割り当てでMainに送ったTrack、**Returns.wav** はディレイとリバーブのウェット成分、**Mix.wav** はマスター処理を通った最終Main出力です。
- ループ設定でも収録は最初のSong終端までです。残響を長く残すには最後のセクションを延ばします。収録中にSTOPで中止でき、**SHIFT＋Top6「CANCEL STEMS」** は演奏を続けたまま収録を中止します。11本を閉じてから完成フォルダーが現れます。電源断などで途中の `.tmp` フォルダーが残る場合があります。

単独Trackや別の内部バスを録る場合はREC SOURCEで選択できます。外部レコーダーへはMK3 LINE OUTから録音できます。

本機のPi USB-CをPCにつないでも、汎用のUSBオーディオ／MIDIデバイスやSDストレージになるとは限りません。USB-Cのファイル操作は専用のMGF1 CLI、ネットワーク経由ではEthernetのFILE TRANSFERを使います。詳しくは後段の転送手順を参照してください。


---

## 9. 外部MIDI機器と連携する

### 外部シンセを鳴らす

![AUTO / MIDI](manual/midi.png)
![MIDI + SHIFT：INPUT CH / INPUT TRACK](manual/midi-input.png)

1. MK3 <strong>MIDI OUT → 外部音源MIDI IN</strong>、外部音源のAudio Out → MK3 LINE INまたは別ミキサーへ。
2. 空きTrackを選び、ENGINEで<strong>MIDI OUT</strong>。
3. <strong>AUTO → Top4「MIDI」</strong>。K1 `CHANNEL`を外部音源の受信chに合わせます。STEPで少数のノートを入力してPLAY。
4. CCはK2 `CC`、K3 `CC VALUE`。受信機の説明書のCC番号を使用します。SHIFTでLock編集になる項目があります。
5. 音声を本機へ戻す場合はCHANNELのROUTINGで`INPUT BUS`と`MONITOR`を設定。入力を音声素材にしたい場合はREC INPUT。

MK3のMIDI OUT → MIDI INの短いループバックでは、全16chのNote・CC・Program・Pressure・Pitch BendとClock／transportをやり取りできます。詳しくは[ハードウェア](hardware.md#din-midi)を参照してください。DIAGNOSTICSのMIDIカウンターは内部の送受信数で、外部機器へ届いたことの保証にはなりません。外部音源では最初に1音のNote On/Offを確認してからClockや複雑なCCを使います。

### 外部鍵盤で本機を弾く

外部鍵盤MIDI OUT → MK3 MIDI IN。<strong>AUTO → MIDI → SHIFTを保持しK1「INPUT CH」・K2「INPUT TRACK」</strong>でchをTrackに割り当てます。Offなら鳴りません。入力経路はプロジェクトに保存されます。Sustain、Pitch Bend、Pressureには処理がありますが、MPEの独立したノート表現ではありません。Pad pressureもTrack単位の表現です。

### Clock同期

AUTO / MIDIのK8 `SLAVE CLOCK`を使うと外部Clockのテンポに追従します。<strong>位相ロックを完成させたslaveではありません。</strong> BPM表示が合うことと、外部機器の頭拍が長時間一致することを分けて確認します。外部Clock追従では本機からのClockエコーを抑制します。DINループを作らず、まず一方向で試します。

### RPN / NRPN

![RPN / NRPN](manual/nrpn.png)

<strong>AUTO + SHIFT + Top4「RPN / NRPN」</strong>。K1 SLOT、K2 ENABLED、K3 NUMBER、K4 VALUE、K6 TYPE。4slot／Trackを共有します。値はraw 14-bitで、受信機側の意味や許容値は機器ごとに異なります。使う番号を確認してから有効化してください。

### DAWとMIDIファイルを交換する

![PROJECT + SHIFT / MIDI記録](manual/midi-export.png)

| 方向 | 手順と限界 |
|---|---|
| 外部MIDI向けの演奏を書き出す | FILE → SHIFT+Top4で開始／停止。`RECORDINGS/MIDI00.MID`等に連番保存。Engineが出力queueへ受理したイベントで、物理送達の証明ではない |
| 内部音源のノートを書き出す | FILE → SHIFT+Top5で開始／停止。Track1–16をMIDI ch1–16へ記録。外へノートを送る操作ではない |
| .MIDを取り込む | FILESで.MID/.MIDIを選び、K2 TRACK、K3 MIDI CHを設定。<strong>SHIFT+Top4「IMPORT MIDI」→ 4-D押込みで確定</strong>。確定時のPattern／TrackのStepをまとめて置換。進行中も左で取消。失敗・取消は元データを保持し、成功はEVENTSでUndo可  GMの複数のヒットが同じセルに入る場合は元の件数・残る件数・衝突件数を表示します。再度4-Dを押すと各セルの最後のヒットを採用し、左で取り消せます。 |

書出しはSMF0、1msのSMPTE時間。曲のtempo map、Clock、Transport、SysEx、すべての音色Modulationを完全保存するものではありません。取り込みはSMF0/1、最大256KiB・選択chの4096イベント、256Step、8音／Step、空きAutomation 2レーンの範囲です。<strong>Tempo mapは無視</strong>します。変換・省略メッセージを確認し、DAWで聞き比べてから採用します。音色自体を渡すにはWAVが必要です。

![MIDI Import確認](manual/midi-import-confirm.png)


---

## 10. 実例：1曲を通して作る

この章では、新しい曲を1つ作り、ドラムとFMの手弾き録音、FX、曲の録音、保存と再開までを順に操作します。各実例は独立しているので、必要なものだけを参照しても構いません。実例は同じ曲で続け、Track A＝Kick、B＝FM、C＝内部録音の素材として使います。

### 準備

残したい編集があれば、SAVEの完了を待ちます。MK3とPi、出音を聴く機器を用意します。MainとCueの聴き分けには、LINE OUTの試聴先とPHONESの両方を使います（片方だけでも、聴き分け以外の実例は進められます）。

画面上のTopは左から1–8、下のノブはK1–K8、Pad1は左下です。

### 新規曲でドラムを鳴らす

**FILE → Top7 PROJECT → Top3 NEW → 4-D押込み CONFIRM**で新規曲を作ります。**A → PLUG-IN → Top5 ENGINE**からK1 FAMILY／K2 ENGINEでKICKを選び、Top5 DEFAULT SOUNDで決定。**STEP → Top1「1 - 16」**でK1 TEMPO＝120、K8 LENGTH＝16にし、**Pad1・5・9・13**を押して**PLAY**。

画面の4ステップ、パッドLED、4つ打ちの出音が一致します。パッドを離しても押下表示は残りません。

### FMを手弾き録音し、音色とStripを触る

**B → PLUG-IN → Top5 ENGINE**でFMを選ぶ。**KEYBOARD → REC**、再生中の1小節に2音だけ弾き、再度**REC**で解除。**STOP → PLAY**で記録を聴く。**PLUG-IN → Top1 GENERATOR → K2 INDEX**を少し変え、**EVENTS → SHIFT+EVENTS**。**Top2 TONE → K3 CUTOFF**を動かす。**PITCH → Stripを動かして離す、MOD → 同様、NOTES → 同様**。MODの変化が分かりにくければTONEのK8 LFO HZを動かし、Cutoffを少し下げて聴く。

手弾きした音がそのまま再現し、INDEXの値・図・音が連動します。Undo/Redoで操作を戻せます。Stripを離すと音程／変調の加算が戻り、NOTESの追加発音が止まります。FMのTop3 FIXED ENVは編集用ADSRではありません。

### FXとMain/Cueを聴き分ける

Bを選んだまま**CHANNEL**でFXへ移り、**Top1 SEND FX**。K8 DLY SENDとK1 DELAY MIXを少し上げて反復音を聴く。**CHANNEL → ROUTING**へ戻り、K5 TRACK BUSを**Main → Cue → Main**と切り替える。GROUP FXが出た場合はTop1 MAIN / CUE。

FXの表示と聴こえる効果が対応し、Bの直接音が指定した出力へ移ります。AのKickはMainで鳴り続けます。Sendの残響は別経路なので、直接音と区別して聴きます。

### 曲を録音し、波形とトリムを整える

再生を続け、空きCを選んで **PERFORM → SHIFT+Top8 LIVE TOOLS → Top5 RECORDING** を開きます。K1 RECORD BUSをMain、K3を2 BARSにして **Top8 RESAMPLE** を押します。録音開始表示後に**D**へ切り替え、完了を待って**C → SAMPLING**へ戻る。**SHIFT+Top6 PREVIEW**で録音を聴き、表示されたSTOP PREVIEWで止める。**Top2 TRIM**で波形とK1 START／K2 ENDを見て、STARTを少し動かす。**STOP → PAD MODE → Pad3**で編集後の素材を鳴らす。

2小節で録音が終了し、Cに素材が割り当たります。Dは変わりません。KickとFMが録れ、波形とトリム位置が表示されます。PreviewはCueで鳴り、停止できます。MainとCueを別々に聴ける場合は、Preview中もMainで元の曲が流れ続けます。

### 名前を付けて保存し、開き直す

録音とPreviewが終わった状態で、**FILE → Top7 PROJECT → Top4 SAVE AS**で未使用の曲名（例`My Song 01`）を入力し、**Top1 APPLY**。完了後、**STEP → K1 TEMPO**を123へ変更して**SHIFT+FILE**で上書き保存します。いったんTempoだけを110へ変え、保存せずに**FILE → Top2 OPEN**。FILESで今保存した曲を選び**Top1 OPEN**、確認画面が出たらCONFIRM。

曲名が付き、Tempoは保存した123へ戻ります。PLAYでA/Bのノート・音色・FXが再現し、Cの素材とトリムも残ります。

### 次回の起動から制作を再開する

次に電源を入れて起動すると、保存した曲が自動で開きます。**PLAY**し、Cの素材も**STOP → PAD MODE → Pad3**で鳴らせます。曲名・Tempo 123・A/Bの演奏と音色・FX・Cの素材／トリムがそのまま残っています。Undo履歴と演奏中のStrip位置は復元されません。

### ルーパーとAUDIOトラックを加える

同じ曲へ、ルーパーと線形のAUDIOトラックを追加します。

- **Wetループと追録** — 空きDでPERFORM → Top8 LOOPER。K2 INPUTをBのInsertまたはFader、K3 Bars、K4 2に設定。PLAY中にTop5 RECORD。2小節で終了後、BをMuteすると、Dから録音した音とFXが聴こえます。Bを戻し、K5 FEEDBACKを0.5、Top6 OVERDUB → 完了待ち → SHIFT+Top6 TAKE UNDO。Top7で停止／再開します。ループは小節頭で動作し、追録とUndoで音の違いが分かります。周回表示と出音が対応します。
- **線形音声を録る** — Songに8小節の区間を用意して有効化。Top2 TIMELINEで空きEを選びTop2 CREATE AUDIO、K8 INPUTをMain。SongのPLAY中、Top5 RECORD、1小節以上待って再押下。K3で配置を後ろへ1小節移動、K4／K5で端を少しtrim。Top6 DUPLICATE、Top7 DELETE CLIP → Top1 CONFIRM、SHIFT+Top6 TAKE UNDO。**STOP → PLAY**で配置を聴きます。録音開始位置・移動・trim・複製が図と音で一致します。保存すれば、次回の起動時にもDのループとEの配置が残ります。

### Patternを替えても音作りとミックスが残る

Bの音量・pan・insertを設定し、CLIPのCOPY／PASTEで別Patternへ複製。1打だけ変えて交互にlaunchし、PASTEのUndoも実行します。切り替わるのはフレーズだけで、設定した音色・音量・pan・insertは残ります。

### PRESETの起動時コピーとNONE

自分でSTORE POOLした枠を、CLIP → FOLLOW EDIT → K5 PRESETで指定してlaunch。起動後に同じpool枠を編集し、NONEのPatternへ移ってから指定Patternを再launchします。pool編集だけでは再生中の音色は変わらず、NONEでも装着音色を維持し、指定Patternの再launch時に新しいpool値へ変わります。STOPだけでは再装着されません。

### 外部機器と組み合わせる

DIN接続の外部機器がある場合の実例です。機器がなければ読み飛ばしてください。

- **DINで外部音源を鳴らし、その音を録る** — **MK3 MIDI OUT → 外部音源MIDI IN**とつなぎ、外部音源の音声を聴けるようにします。空きDをENGINEでMIDI OUTにし、**AUTO → Top4 MIDI → K1 CHANNEL**を受信chへ合わせる。**STEP → Pad1 → PLAY**で1音を繰り返し、**STOP**で止めます。外部音源が指定した音高で鳴り、停止後にノートは残りません。LINE接続もできる場合は外部音源OUT → MK3 LINE IN、ROUTINGのMONITORはOFF、空き**E → SAMPLING → SHIFT+Top5 REC INPUT**。PLAYで数秒録り、**SHIFT+Top5 STOP RECORD**の完了後にSTOP、**SHIFT+Top6 PREVIEW**で聴きます。EのWAVに実音が入り、意図した片ch／両ch構成で再生できます。
- **外部鍵盤で内部音源を弾き、音符を録る** — DIN出力ケーブルを外し、**外部鍵盤MIDI OUT → MK3 MIDI IN**とつなぎます。空きFをVA SAWなどの内部音源にする。**AUTO → Top4 MIDI → SHIFT+K1 INPUT CH／K2 INPUT TRACK**で鍵盤chをF（Track6）へ割当。**KEYBOARD**へ移り、鍵盤の1音を押して離すと、Fが鳴り、設定されたReleaseの後に止まります。**REC → PLAY**で1小節に2音を弾き、RECを解除して**STOP → PLAY**。録音した音符がFに残り、再現します。SAMPLERのRECは音声録音なので、この実例ではKEYBOARDを使います。
- **外部Clockへテンポを追従させる** — 同じ一方向のDIN接続で、Clock送信できる外部機器をmasterにし、**AUTO → MIDI → K8 SLAVE CLOCK＝ON**。120 BPMで短く再生し、100 BPMへ変更すると、本機のTempoと演奏速度が追従します。これはテンポの追従で、頭拍の位相同期ではありません。終了後はSLAVE CLOCKをOFFへ戻します。

### 音源を試す：WAVETABLEとVA

- **WAVETABLEの連続変化** — SYNTH → Top5 ENGINEでWAVETABLEを選ぶ、またはFILESのFACTORY/Presetsから`WT Glass Motion.mgxp`を装着。鍵盤／パッドで鳴らし、GENERATORのK1 POSITION、K2 SCAN DEPTH、K3 SCAN RATEを回す。K4 ATTACK、K5 RELEASEで立上がりと余韻を変えます。波形位置の変化が音に連続して現れ、ノートを離すとrelease後に消音します。Curveはテーブル資産の波形模型を塗り、下の帯に宣言scan範囲と実scan位置を表示します。無音時は宣言POSITIONの静止模型となります。
- **WAVETABLEのワープと位相変調** — SYNTH → Top4 DETAILSで、K1はBend ±・Sync・PWM・Asymの切替、K2はワープの向きと量です。K3は内部正弦モジュレーターの周波数比（演奏音の0.25〜8倍）、K4は変調量です。K5 UNISONは1音あたりの発振器数（1〜7）、K6 DETUNEは外側の声の音程差（セント）、K7 SPREADはステレオの広がりです。発振器数の合計が機種の上限に達すると、新しい発音を制限します。右画面にはPOSITIONで指定した波形の搬送波1周期分の模型が表示されます。発音中はこのトラックで最後に鳴らした声の音高に応じて制限されたワープ量と変調量を使い、無音時はC4を基準に表示します。演奏中の実波形・スペクトラムには4-D押下で切り替えられます。K5を1声、K2とK4をゼロにすると従来のテーブル音になります。高音域では再生できる倍音と変調側波帯を合成します。以前のプロジェクトもそのまま読み込めますが、ワープや位相変調を使った高音は音色が変わる場合があります。
- **VAの波形とADSR** — ENGINEでVA DUAL、または`VA Wide Saw.mgxp`を装着。GENERATORのK1 OSC 1、K2 OSC 2、K3 DETUNE、K4 OSC MIX、K5 CUTOFFを動かす。Top3 ENVELOPEのK3 ATTACK／K4 DECAY／K5 SUSTAIN／K6 RELEASEを変更。波形・混合・うなり・フィルタと、押下中／離した後の包絡が操作に対応します。詳細値のPWM／SUB／NOISE／RESONANCE等はPreset／宣言スキーマに保持されます。

### 演奏を焼いてプリセットにする（BAKE PRESET）

音源Trackに1小節のフレーズを作り、SYNTHのSHIFT+Top8 BAKE PRESETへ進みます。初期入力はそのTrackのFader後。PLAYし、SHIFT+Top4で小節数、SHIFT+Top6 RESAMPLEで録ります。完了すると同じTrackがSamplerになりTRIMへ移ります。K1 START／K2 ENDで端を整え、Top8 ROOT / ZONEへ。K8 ROOTを録った音の基準鍵に、K6 KEY LOW／K7 KEY HIGHを鳴らす範囲に設定します（初期は1ゾーン、全鍵域、root 60）。Top8 SAVE PRESET → 名前入力 → Top1 APPLY → PROJECT Top5 COLLECT。

`PRESETS/<名前>.mgxp`と`PRESETS/<名前を大文字化>-EXPORT/PRESETS/preset.mgxp`＋`ASSETS/`ができます。Exportフォルダごと持ち出して装着でき、鍵盤で音高が変わります。素材欠落・CRC不一致では装着せず、元の音を保ちます。最後はTop8 DONE。SHIFT+Top8は案内終了です。

BAKEの入口は単体の内部音源Track用です。Kitは通常の録音操作で各Padへ割り当てます。BAKEは単一録音のピッチ再生です。自動マルチサンプル収録ではありません。録音先は選択Trackで、その音源をSamplerへ置き換えます。元の編集可能なシンセ音色も残したい場合は、先に名前付きPresetへ保存してください。Trackの音量・FXは録音後も残ります。FXを含む入力を焼いた場合は、必要に応じて元のFXをbypassし、重ね掛けを調整してください。Track変更／Project読込みで案内は終了し、録音失敗時は進みません。名前入力を取消したときはTop8 SAVE PRESETから再開できます。案内中のTop8以外は通常操作のままです。COLLECTは保存済みPresetを素材付きで出力するため、保存後に音作りを変更した場合は保存し直してください。

### 機能と操作の入口

基本の流れで扱わなかった機能は、使うときに次の入口から試せます。各操作の詳細は本書の該当章を参照してください。

| 機能 | 操作の入口 |
|---|---|
| Kit／Slice | 4章のFACTORY KITで2padを鳴らす、または録音した素材をAUTO CHOP→MAP PADS |
| Clip／Scene／Arrangement | 6章の手順でPatternを1つ複製・1打変更→2Sceneを保存→REC ARRANGEで順にlaunch→END TAKE→PLAY |
| Lock／Automation／Macro／Morph | 3・7章から使う機能を1つ選び、Cutoffだけを動かす |
| Overdub | 5章の条件に合う1小節takeへInputを1回重ねる |
| 別名保存／素材持出し | 8章のSAVE ASで別名保存→元曲をOPEN、またはCOLLECTのフォルダー全体をPCで開く |
| SMF交換 | 9章で1小節を.MID記録→DAWで確認→空きTrackへIMPORT MIDI |
| FILES管理 | 未使用の素材1件をRENAME、空フォルダーをNEW FOLDER→DELETE |


---

## 音源の詳細

### 追加音源 RESONATOR / TEXTURE

**PLUG-IN → Top5 ENGINE → K1 PHYSICAL → K2 ENGINE → 4-D押下**で選びます。RESONATORはパッド／ノートで内部エキサイタを鳴らす音源、TEXTUREは選択した入力を連続処理する音源です。

| 音源／ページ | Topボタンとノブ操作 |
|---|---|
| RESONATOR | Top1 RESONATOR。K1 Model、K2 Structure、K3 Brightness、K4 Damping、K5 Position、K6 Level、K7 Pan |
| EXCITER | Top3 EXCITER。K1内部Polyphony 1/2/4、K2 FM（半音）、K3 Transpose（0–60半音） |
| GRAINS | TEXTUREのTop1。K1 Mode、K2 Position、K3 Size、K4 Pitch、K5 Density、K6 Texture、K7 Freeze、K8 Level |
| BLEND | Top3。K1 Dry/Wet、K2 Spread、K3 Feedback、K4 Reverb、K5 Level、K6 Pan |
| INPUT / QUALITY | Top4。K1入力源、K2品質、K3 Freeze、K4 Trigger、K5 Gate |

TEXTUREで外部音を使う場合は**Top4 → K1 Line In**を選び、MK3のLINE INに入力します。TEXTUREのMODE=GRANULARでは**Top1 → K5 DENSITYを75〜100%**にして粒を出します。中央付近は原典どおり粒の発生が止まる範囲です。内部音を加工する場合は同じK1で`Dry 1`、`Fader 1`、`Group A`などを選びます。内部バスには1フレームの遅延が入ります。両音源ともTop2 TONEで本体共通フィルタ等を調整できます。TEXTUREのモジュレーション設定はTop6 MODULATIONです。

品質は`32k 16b ST / MO`と`16k 8b ST / MO`の4種類。原典どおり低品質／Monoほど記録時間が長くなり、音質も変わります。音が入った後にFreezeをONにして固定します。モード／品質変更で原典のバッファが初期化された場合は、画面中央の**BUFFER RECORDING / BUFFER FROZEN**が実状態を示します。FreezeをOFF→ONにして再固定してください。TriggerはOFF→ONで1回発火、GateはONの間有効です。ノート入力でもTriggerが発火します。

Project保存は設定値を保存します。TEXTUREの録音メモリ、Freeze済み音声、残響は保存しません。残したい音は既存のREC SOURCE／ResampleでWAV化してから保存・COLLECTしてください。停止中でもTEXTUREは入力を処理します。Panic後はStart／ノート／音源再選択で再開します。

画面はレンダラで生成したイメージです（実機LCDの写真ではありません）。

![RESONATOR](manual/engine-14-page-0.png)
![EXCITER](manual/engine-14-page-2.png)
![GRAINS](manual/engine-15-page-0.png)
![BLEND](manual/engine-15-page-2.png)
![INPUT / QUALITY](manual/engine-15-page-3.png)

#### 操作例

- **RESONATORを鳴らす** — 空きTrackでENGINEから選び、パッドを鳴らしながらTop1のK1で3モデルを切り替えます。Top3 EXCITERでPolyphonyを4にすると、和音や連続したノートの響きが重なります。
- **TEXTUREの入力とFreeze** — 別Trackで音を再生し、TEXTUREのTop4 INPUT / QUALITY → K1でそのTrackの`Dry`を選びます。Top1でDensityを75%以上にし、Top3 BLENDでDry/Wetを100%へ。各モードを1回ずつ選び、数秒入力した後にFreezeをONにします。品質変更後はFreezeをOFF→ONにして再固定し、BUFFER表示と音の変化を見ます。
- **設定の保存** — 2音源を含むProjectをSAVE→OPENすると、Model／Mode・Input・Quality・ノブ値が戻ります。TEXTUREのFreeze済み音声は保存対象外なので、音を残す場合は先にWAVへResampleします。

### Plaitsの編集

ENGINEのPlaitsは「PLAITS 24」です。「PLAITS OSC」はありません。SYNTH → COREでMODELとHARMONICS／TIMBRE／MORPH／DECAY／COLORを選びます。MODELは24モデル、5値は0–100%の表示です。FMのRATIO／INDEXも同じ宣言値の操作系です。

### FM 6とDX7バンク

従来FMとは別にENGINEから**FM 6**を選べます。COREのK1 PATCH（0–95）、K2 BRIGHTNESS、K3 ATTACK、K4 RELEASE、K5 MOD DEPTHを使います。ATTACK／RELEASEは次の発音から反映。FACTORY/PresetsのFM6 Electric Piano／Wineglass／Metal Padも入口です。

外部32音色bankは停止してFILESから`.syx`を選び**OPEN**。`Presets/DX7-番号`に32個の名前付き`.mgxp`を作り、そのフォルダを開きます。音色を選んで装着・試聴してください。各Presetは元パッチを内包し、元syx不要、256枠poolは空きのままです。import音色のPATCH=-1を変更すると内蔵bankへ切り替わります。

- **操作例** — Electric Piano／Wineglass／Metal Padを順に装着して演奏します。BRIGHTNESSとMOD DEPTHを回し、ATTACK／RELEASE変更後に再発音します。手持ちの32音色syxをOPENし、32ファイルから1つ装着、保存・再装着します。音色・余韻・操作が反映され、元bankは保持されます。

### SoundFontバンク

FILESで`.sf2`を選び**LOAD**。選択Trackへバンク内の最初の音色を装着します。**SYNTH → CORE**のK1 **BANK**、K2 **PROGRAM**（どちらも0始まり）、K3 **TUNE**、K4 **GAIN**で編集。存在しないBANK／PROGRAMの組合せは無音です。メーカーの音色一覧が1始まりならPROGRAMは1を引きます。同梱のFluidR3 GMはASSETS/SOUNDFONTSから開けます。

通常のSAVE PRESETはSF2のパスとCRCを参照する小さい`.mgxp`を作ります。持出しはCOLLECTを使い、Presetとassets内のSF2をフォルダごと運びます。元SF2を変更・削除してCRCが一致しない場合は装着を保留し、現在の音色を保持します。SF2はRAMへ読み込みます。大容量bankや全SF2機能の再現は保証していません。

- **操作例** — FluidR3 GMを使う音色で発音し、離鍵で消音することを確かめます。手持ちSF2をLOADし、BANK／PROGRAMから音色を選んで、SAVE PRESET → COLLECTし、同梱Presetを再装着します。音色・velocity・音域・releaseがそのまま再現されます。存在しないprogramは無音で、素材が欠けた場合は現在の音色が保持されます。

### 大きいSoundFontを開くとき

FILESでSF2またはSoundFont PresetをLOADすると、ロード中も現在の音色を保持します。画面・入力・音声とは別のworkerがデコードし、完了後に装着します。ロード中に割当て先Trackや音源の割当てを変えた場合は、その新しい内容へ上書きせず取り消します。容量・CRC・素材の検証に失敗した場合も元の音色を維持します。すべてのSF2が読み込める保証ではありません。

### 追加音源 ADDITIVE／PHASE DIST

1. SYNTH → ENGINEでADDITIVEを選びLOAD。GENERATORのノブ1–5でBRIGHTNESS、ODD / EVEN、FOCUS、WIDTH、MOTIONを変更する。
2. Top3 ENVELOPEへ移りノブ3–6でATTACK／DECAY／SUSTAIN／RELEASEを変更。鍵盤パッドの押下・保持・releaseを聴く。
3. PHASE DISTへ切り替え、GENERATORのWAVE／DISTORTION／ENV DEPTH／MOTION／RATEとENVELOPEを操作する。
4. FILESからFACTORY/PresetsのADD Organ／ADD Moving Glass／PD Pulse Bass／PD Curved Padも装着できます。

### LAYER

1. 単独音源のSYNTH → PROJECTのK4 POOL SLOTで空き枠を選び、一覧のSTORE POOLを4-D押下で子用Presetを登録する。別の子も必要な分だけ登録。
2. ENGINEでLAYERを選びTop5 DEFAULT SOUND。装着後のLAYER面でノブ3の候補poolを選択→Top3 USE CHILD。ノブ2で次のChildへ進み、最大4層まで追加する。
3. K8 EDIT PAGE=MIXでは、同じノートで全域の層が鳴ります。ノブ4 LEVEL／5 PAN／6 DETUNEの変更は次のノートへ反映されます。Top4 REMOVE → Top1 CONFIRMで子を取り除きます。
4. FILESで名前付きPresetとして保存し、COLLECTで持ち出して再装着できます。poolを変更しても保存済みLayerの音は変わりません。
5. K8 RANGEでKEY LOW/HIGHとVEL LOW/HIGHを設定すると、音域・強弱で鳴る子が切り替わります。K8 FX 1/FX 2でInsert、SENDSでSendとLEAF FXを編集する。外側のTrack FXも併用できる。
6. 長いreleaseで連打した場合、VOICE COSTがCAPACITYを超えると（CAPACITY EXCEEDED表示）、新しいノートの一部が鳴りません。既存のノートが片層だけ途切れることはありません。

### VA DUALの同時発音

VA DUALは**総同時16音保証／32音はベストエフォート**です。共有ボイスpoolは32枠で、他音源やLayerと共用します。32音の選択を禁止したり、音色・品質・保存データを変更したりするものではありません。16音の固定演奏窓は、Project切替・停止やすべてのFX併用時のdeadlineを保証するものではありません。DSP予算を超える場合は理由が表示されて装着が拒否され、再生中の音色・品質が勝手に変わることはありません。

### シンセ拡張の操作

ENGINEで **FORMANT** を選び、**GENERATOR**のK1 MODEでFORMANT／VOSIMを切替。K2 VOWELで母音を連続移動し、K3 FORMANT SHIFT、K4 SHAPE、K5 MOD DEPTHで声の響きを変えます。**ENVELOPE**はK3 ATTACK／K4 DECAY／K5 SUSTAIN／K6 RELEASE、**TONE**は従来のトラック共通処理です。

**GRANULAR** はTEXTUREの入力エフェクトとは別の、サンプルを鍵盤で弾く音源です。ENGINEでGRANULARを選び、FILESでWAVをLOADすると、その音源を保ったまま素材を割り当てます。FILESのROOTを素材の基準鍵に合わせてください。GENERATORはK1 POSITION／K2 SIZE／K3 DENSITY／K4 TEXTURE／K5 SPREAD。ENVELOPEはFORMANTと同じADSR配置です。JITTER／FREEZE／PITCH OFFSETは詳細パラメータにあり、本体の演奏ノブには増設しません。FREEZEは初期buffer充填の256ms後に有効になります。Pi 4 では全トラックで4声を共有します。Pi 5 では共有 DSP 予算の範囲で上限が増えます。上限に達すると、リリース済みの音を優先して置き換え、該当する音がなければ置き換え可能な発音中の音から最も古い音を選びます。素材欠落やCRC不一致では装着を止め、現在音色を保持します。

VA DUALの既存演奏ノブはそのままです。詳細区分にはHARD SYNC／CROSS MOD／PITCH ENV・DECAY／SUB WAVE／FILTER TYPE／SVF MODE／FILTER MORPHがあります。詳細エディタ本体はないため、これらは本体の演奏ノブからは編集できません。

**FX → INSERT**のTYPEで **PITCH SHIFT**（SHIFTは-12〜+12st、MIXは共通slot MIX）または **ROTARY**（SPEED=SLOW／FAST／BRAKE、DRIVE、共通MIX）を選べます。PitchのB操作は空欄です。Rotaryは2回転体と分岐線、Pitchは処理経路とdry/wet合流を表示します。線図は構造の説明で、回転位相の実測表示ではありません。

![ホストrendererのPitch Shift経路](manual/effects-pitch-shift.png)

![ホストrendererのRotary構造](manual/effects-rotary.png)

**SAVE PRESET AS／OVERWRITE PRESET** の **K3 INCLUDE FX** は保存操作開始時にOFFです（名前衝突の確認では選択を維持）。ONでそのトラックの2つのInsertとDelay／Reverb Sendを保存。再装着時に音色とまとめて反映し、Undoも一度で戻せます。OFFで保存したPresetは装着先のFXを変更しません。Track音量・pan・compressor・master FXは含めません。ホストで設定したPreset出力トリムはINCLUDE FXに関係なく保存・LOADされ、Layer／Kit全体のInsert後へ適用します。トリムのない既存ファイルは等倍です。本体の編集ノブは追加していません。pool登録は外側Track FXを含めません。Layerの各子は独立したLEAF FXを持ち、外側のINCLUDE FXに関係なく保持します。PREVIEWは同梱FXがあれば一時適用し、停止すると元の音色・FX・トリムへ戻ります。FXを含まない音色のPREVIEWでは現在TrackのFXを使います。持出す場合は従来どおりCOLLECTで素材を同梱してください。

![ホストrendererのINCLUDE FX](manual/preset-include-fx.png)

### LFOの拍同期

**MODULATION → Top1 ROUTES → K5 LFO SYNC=ON**。K2がHZからDIVISIONへ変わります。K3 DEPTHを上げ、PLAYすると拍位置に同期します。分割は2/1から1/16まで12種類（付点・三連含む）。再生中のSYNC／分割変更は次拍から反映、STOPでは同期位相を止め、PLAYの先頭開始では拍0へ戻ります。OFFでは元のHZフリーラン。右画面には適用済み分割とライブ位相が出ます。ロック／Automation／MacroにもLFO SYNCとLFO DIVISIONを指定できます。

新保存形式はMGXC13です。MGXC12以前の曲・Preset・Kitは移行せず拒否します。GUIDの同一性は維持します。

Factory LibraryはMGXC13形式の187件（Preset 163＋Kit 24）です。KINDとENGINEで絞り込んで選び、PREVIEWは明示操作したときだけ再生します。保存画面のINCLUDE FXは外側Track FXを対象とし、Layer内のLEAF FXは子の音色定義として保持します。


---

## 演奏機能の詳細

### CHIMERA の声道を演奏する

**SYNTH → ENGINE → PHYSICAL** で CHIMERA を選び、Top5 **DEFAULT SOUND** で確定します。PAD で対象トラックを叩くか、KEYBOARD、CHORDS、STEP で音を鳴らします。右画面に声道の形と空気圧が表示されます。

| 48 kHz での構成 | 使える機能 |
|---|---|
| Pi 5、または Pi 4B Rev 1.5（8 GB、1.8 GHz） | 人声3種と BESTIARY 4種の全7モデル。UNISON 1 で1声道と TALK 4スロットを併用 |
| その他の Pi 4 | 音色編集と TALK |

トラック、シーン読み上げ、LAYER の子音色で1声道を共有します。5つ目の TALK を有効にすると、発音中の CHIMERA と同じ LAYER の子音色も停止します。手動操作では確認画面に対象トラックが表示されます。記録済みのロックやシーン変更はそのまま反映されます。FX の INSERTS または CHAIN で、最後に停止したトラックと TALK 数を確認できます。

プリセットの試聴が上限を超えると、演奏を続けたままブラウザに理由を表示します。Pi 4B で音が止まる場合は[クロックと電源の条件](known-limitations.md#performance-ceiling)も確認してください。

- **GENERATOR** の K1〜K5 は従来どおり TONGUE X、TONGUE Y、JAW、LIP ROUND、BREATH です。
- **ARTICULATION**（Top3）は2ページです。同じボタンで切り替え、舌先の位置と反り、舌根、唇、唇と歯の接触、軟口蓋、喉頭、喉頭蓋側、仮声帯、舌の側面と背面を調整します。
- **VOICE**（Top4）では BODY（成人男性・成人女性・子ども）、ビブラートの深さと速さ、グライド、圧力、息漏れ、MODE、SPECIES を設定します。圧力と息漏れは BREATH への追加調整です。ボディと詳細設定は音色に保存します。ボディ切替時はいったん消音し、声道を作り直します。

右画面は右向きの頭部断面です。NASAL は鼻腔、TONGUE は舌、LIPS は唇、GLOTTIS は声門を指します。SYNTH で対応するノブを一つタッチすると、調整する部位の引き出し線が点灯します。REST SHAPE はモデルの安静形状、LIVE は発音中の形状です。AIRWAY GAP は声道の16か所で測った内壁と外壁の間隔を表します。その下の AIR PRESSURE は左から喉、右に向かって唇までの瞬時の圧力を示します。CONTACT の点は表示中の断面で壁同士がほぼ接した場所です。PLAY で舌を大きく上げると、鍵盤を押したままでも気道が閉じて音が小さくなることがあります。

GENERATOR の5つのノブは、鍵盤を押したままでも音に反映されます。MODE と BESTIARY の SPECIES の変更は次の発音から有効です。人声では VIBRATO RATE は DEPTH を上げると聞き取れます。LATERAL は舌先で口の中央を塞いだときの側面の通り道を調整します。SPREAD は UNISON が2以上のときに効きます。BESTIARY では種ごとの GENERATOR ノブを使います。人声用の舌・唇・喉頭の設定は、人間のモデルで発音するときに効きます。ゾウの TRUNK FINE と TRUNK MIX は同じ口・鼻の配分を調整し、可動幅はそれぞれ全体の25%と75%です。

**VOICE → SHIFT+K8 VOICE MODE** で **POLY**（初期値）、**MONO**（最後に押したノートを優先）、**LEGATO**（最後のノートを優先し、ゲート継続中はグライド）を選びます。

VOICE の K7 **MODE** で次の演奏を切り替えます。MODE、SPECIES、VOICE MODE は音色の設定として保存され、VOICE から編集できます。

- **PLAY** は音程を持つ声道シンセです。
- **BEATBOX** は半音4つごとにキック、スネア、クローズドハイハット、オープンハイハットです。C4〜D♯4 がその順で鳴ります。クロマチックの KEYBOARD パッドで弾くか、STEP に同じノートを入力します。STEP のスウィングとクロック設定が使えます。
- **SPEAK** はノート番号に割り当てた IPA フレーズを一定の速さで発話します。
- **SING** は同じ割り当てを使い、STEP の発音位置に最初の母音ターゲットを合わせます。前に再生時間があるときは子音が先行し、そのステップから再生を始めた場合は母音から入ります。音程はノート、発音時刻はテンポに従います。同じ音程・同じフレーズのステップが続くと、歌唱中のフレーズはそのまま進みます。
- **BESTIARY** は VOICE の K8 **SPECIES** で鳴禽、アザラシ、アリゲーター、ゾウを選びます。GENERATOR のノブは種ごとの音を調整し、右画面にモデル内での相対的な気道の長さ・太さと、各部の圧力を示す色を表示します。

#### Speak／Sing のファイルを取り込む

[USB ファイル CLI](reference/usb-files.md)で、UTF-8 の `.ipa` ファイルを転送します。CHIMERA のトラックを選択し、**FILE → ASSETS → SPEECH** でファイルを選び、Top4 **LOAD** を押します。そのトラックの **VOICE → MODE** を **SPEAK** または **SING** に切り替えます。調音スコアは再生前に生成され、トラックへの割り当てはソングに保存されます。トラックを SOUND プールや .mgxp プリセットに保存すると、フレーズを別のトラックやソング、ステップの SOUND 参照、LAYER の子音色に持ち運べます。トラックに割り当てた IPA がある場合は SOUND のフレーズより優先します。0.9.6 の CHIMERA 音色を含むデータは旧形式のため、作り直してください。停止中に MODULATION → MIDI → SHIFT+K8 で再生位置を変更するか、MIDI Song Position Pointer で途中から再生できます。

各行は MIDI ノート番号（0〜127）、タブ1文字、IPA フレーズです。1ファイルは最大8件、各フレーズ16記号、全体1024バイトです。Sing では `1/2` と書くとパターン1のステップ2に割り当てられ、そのステップではノート番号より優先します。空行と `#` から始まる行は読み飛ばし、スペースと `.` は短い間になります。対応記号は `a ɑ i u ɯ e o ə ɛ æ ɔ ɪ ʊ ɐ ʌ p b m t d n ɾ l k ɡ g ŋ s z ʃ ʒ f v h ç x w j` です。非対応の記号があればファイルを拒否します。次の例では番号とフレーズの間にタブを入れます。

```text
60	ka
62	ʃi
64	ma.ki
1/2	mi
```

### 音源別Morphと素材の持ち出し

PERFORMのSTORE A／STORE Bは、選択中のセットへ共通操作値と各音源の宣言値を保存します。4組のA/BにはMODELやADSRも含みます。音源を別エンジンへ変更すると、そのTrackの全セットを現在値に揃えるため、以前の音色のMorph値が新音源へ掛かりません。UNDOで音源と4組を戻せます。Group／MasterのMorphはそのままです。

PROJECTのCOLLECTは、曲のTrackだけでなくPreset pool、AUDIO、freeze、sample lockが参照する素材もまとめます。使っていない素材は出力へ含めません。元の曲・WAVは変更しません。WAVESEQ／Tape Micro／SpectralのSAVE PRESETも素材参照を保存します。空枠による内蔵波形は有効ですが、指定したWAVが見つからないPresetは装着を止めます。

### 音源ごとのLock・automation・Macro

AUTOのTop2 AUTOMATION／Top3 MACRO MAP、PERFORM A/B MORPHのSHIFT+Top6 CONTROL ALLでは、対象一覧から共通操作値または選択音源のパラメータを選びます。音源固有の対象には所有音源名を表示します。例えばFMのRATIOを設定してからPlaitsへ変更しても、PlaitsのHARMONICSには作用しません。FMへ戻すと元の編集が再び作用します。Macroの対象Track表示では、異なる音源のTrackが暗くなります。選択マスク自体は保持します。

LEVEL／PAN／CUTOFF等は音源を跨ぐ共通対象です。MODELもautomation／Macro／Lock／Gestureの対象で、次の発音から反映します。STEPでパッドを押したままK2 MODELを回すと、そのステップへMODELをLockします。SHIFT＋K2は従来どおりSOUND LOCKの選択です。Control Allで音源固有の対象を選ぶと、その音源のみに掛かります。新しいProjectのMacro 3既定対象はREVERB SENDです。

- **操作例** — FMのTrackでRATIOをステップLockし、AUTOで同じ音源の対象を選びます。Plaitsへ変更しても、FMの設定が別のパラメータへ掛かることはありません。FMへ戻すと設定が再び作用し、SAVE／OPENでも対象音源が残ります。MODELの変更は次の発音から反映します。

現在の保存形式はMGXC13です。旧形式は読み込みません。未登録エンジンを含むSong／Preset／Kitは `Unsupported engine / current content kept` と表示して装着せず、現在の内容を維持します。codec単体の未知データ保持と通常装着は別の契約です。登録済み音源の未対応宣言を指すLock／automation／Macro／Gestureは、GUID・宣言番号・値を保存したまま再生には適用しません。画面は `Unavailable` と表示し、その値の編集はできません。対象を対応する宣言へ選び直すことはできます。未知の参照先はProject全体で64 GUID、宣言番号は0–31までです。上限を超える場合は読込みを拒否し、現在のProjectを維持します。

### Vocoder INSERT

キャリアにする持続音をTrackで鳴らし、FX → INSERTの**K1 FX1 TYPE = VOCODER**。**K2 MODULATOR**で入力L／R／L+R、**K3 CARRIER = SLOT SIGNAL**、**K4 MIX**で効果量を選びます。マイク等は既存のMK3入力へ適切な信号レベルで接続します。外部音をキャリアにする場合はK3をINPUT L／R／L+Rへ。L+Rのモジュレータは平均mono、キャリアはstereoです。入力がなければwet音は無音です。

TrackのFX1／FX2で外部キャリアを選ぶと、パッドを押さずに入力だけで演奏できます。たとえば声を入力L、持続音を入力Rに接続し、MODULATORをINPUT L、CARRIERをINPUT Rに設定します。SHIFT+STOP（Panic）で外部キャリアを止めると、別のトラックの音源を変更しても消音が続きます。PLAYまたは外部同期時のMIDI Start／Continueで再開できます。

画面の上段は入力音の解析、下段はキャリアへの16-band適用を示します。FX2、pad/group INSERTでも同じ選択名と経路の意味です。

- **操作例** — 持続するVA等を鳴らし、Vocoderを上記で設定します。入力へ声や変化のある音を送り、MODULATORのL/R、内部／外部CARRIER、MIXを切り替えて聴き比べます。入力を止めるとwet音が減衰し、BYPASSで元の音へ戻ります。設定はSAVE／OPENで残ります。

### TALK と母音パッド

**PERFORM → SHIFT+Top8 LIVE TOOLS → Top4 VOWELS** を開きます。CHIMERA トラックでは Top4 で音源の操作に戻れます。Top5 はトラックのインサート 1、Top6 はインサート 2 に TALK を設定します。既存の FX は置き換わるので、スロット名を確認してください。

すでに TALK が入っている場合はその設定を引き継ぎます。

- **K5 BODY** で MALE、FEMALE、CHILD、SONGBIRD、SEAL、ALLIGATOR、ELEPHANT を選びます。TALK は入力音を簡易声道モデルに通すエフェクトです。動物モデルは声道の代表的な経路の長さと太さを使い、鳴き声自体は生成しません。
- **K6** を左に回すと TRACK、右に回すと INPUT です。TRACK ではそのスロットに入る音を加工するので、パターンを再生するかパッドを叩きます。INPUT では外部入力の左右をモノラルにまとめ、ノートを鳴らさずに加工できます。ハウリングを防ぐため、入力レベルを下げてから切り替えてください。
- **K4 MIX** でスロットに入る原音と加工音の比率を調整します。Top7 は設定を保ったままバイパスします。**FX → INSERTS** で母音の位置と声道の開き具合を確認できます。CHIMERA FOLLOW は人声モデルの舌の動きに XY が追従している状態です。Top4 を押しても TALK は有効なままです。

16 パッドの左下がオ、右下がア、左上がウ、右上がイ、右辺の中央がエです。画面の16個の点が実際のパッドに対応します。BESTIARY では四角い格子の横軸・縦軸で左画面に表示した種別固有のマクロ1・2を、押圧でマクロ5を操作します。ノブ1・2で中間の位置も指定できます。圧力は CHIMERA の声圧、TALK ではトラックの PRESSURE で励起の強さを変えます。REC＋PLAY で動きを演奏中のステップへ記録します。各ステップが X・Y・圧力の3つのロックを使います。

CHIMERA の **ARTICULATION** の2ページ目では、K7 が UNISON、K8 が SPREAD です。1音が UNISON 個の声道を使います。SHIFT+K6 の TALK TO TRACK を送り先のトラック番号に設定すると、発音中の舌の動きで送り先の TALK を操作できます。0 で解除します。SHIFT+K5 の SCENE SPEAK をオンにすると、シーン起動時にそのトラックの IPA を読み上げます。シーン1〜16は MIDI ノート60〜75の行を使い、対応行がなければ先頭のフレーズを使います。複数のトラックで有効なら、再生可能な先頭のトラックが読み上げ、ほかのトラックの音量が一時的に下がります。

### ライブ用VOCODERとFX MAP

**PERFORM → Top6 VOCODER** で選択Trackの空きインサートを有効にします。外部音声をInputへ送り、パッドを押してキャリアの持続音を鳴らします。SELECTとパッドでTrackを選びます。初期値は外部L+Rをモジュレーター、インサートに入るTrack音をキャリア、MIX 100%です。K1 MODULATOR、K2 CARRIER、K3 MIXで調整します。両インサートを使用中なら **Top5 USE INSERT 1** または **Top6 USE INSERT 2** で置き換える方を確定します。

**PERFORM → SHIFT+Top8 LIVE TOOLS → Top6 FX MAP** に、Track、割当先Group、Master、LIVEとSongのFX、Presetに含めるFXが並びます。バーは現在の量を示します。Top1とTop5～8でそれぞれの編集面に移れます。各モード見出しにはPLAY／WRITE／ARRANGE／SOUND／MANAGEの家族タグが付きます。

### STEPのTRACKER表示

**STEPを短く再押下**すると16 STEP／64 STEP／TRACKERを循環します。SHIFT＋Top4も同じ動作です。TRACKERは左右LCDに4Trackずつ、合計8Trackを表示。4-Dノブの左右でTrack、上下・回転でstep、押込みで発音のON/OFF。NOTE／VELOCITY等は元のSTEPノブと同じデータを編集します。Padは従来の16step配置です。

**FOLLOW**を点灯してPLAYすると、各列の再生stepを中央に固定して上下のデータが流れます。Trackごとにlengthで折り返すため、異なる長さ・speedでは中央の番号が異なります。逆方向再生でも上下はstep番号順で、次の発火順の予告ではありません。別patternのclipが動く列は編集patternの静止表示です。編集を始めるとFOLLOWを解除し、選択stepを琥珀の枠で示します。再開はFOLLOW。

セルは**step番号／保存NOTE／velocity**。`*`はratchet、microtiming、通常以外のgate、Lock等の存在表示です。詳細は既存のSHIFTノブ／STEPへ戻って確認。DrumKitは同時hit数（H）と最大velocity、AUDIOはstep対象外です。NOTEは保存値であり、transpose等を加算した最終音高ではありません。

- **操作例** — 長さ7と12の2Trackで再生します。TRACKER＋FOLLOWで各列の中央固定と独立wrapを見て、4-D上下で編集を止め、押込み・NOTE・VELOCITYを変更すると、16 STEPに戻っても同じstepが変わっています。Undoで戻せます。ratchet／microtimingを加えると`*`が出ます。FOLLOWの再開と左右のTrack選択も同じ画面で操作します。

### MULTITIMBRAL

1. 使用するInstrumentトラックへ音色を装着し、必要な音色だけpoolへSTORE POOLする。AUDIO／Looper枠はMIDI発音対象外。
2. **PERFORM → SHIFT+Top8 LIVE TOOLS → Top7 MIDI MODULE** へ進みます。MIDIチャンネルとTrackの対応、および進入時に再生停止と発音解除が行われることを表示します。**Top5 ENTER MODULE** で確定します。
3. 外部鍵盤／DAWからCh1、Ch2、Ch16へNote On/Offを送ると、それぞれTrack1、2、16だけが応答します。サステインとCC120／123にも応答します。
4. CC0=0・CC32=0/1→Program Change 1–128（生値0–127）でpool 1–256を選べます。空きslotを選んだときは現在の音色が維持されます。
5. MODULE中は外部Start／Stopを受けてもシーケンサーは停止状態です。MIDI MODULEへ戻り、**Top5 EXIT MODULE** で発音を解除し、通常のMIDI入力ルートに戻ります。シーケンサーはPLAYで再開します。


---

## 画面の読み方

### 拡張画面とノブ一覧

![TRACKER：9行固定の現行画面。](manual/tracker.png)

ノブに触れている間、変調のかかった項目ではSETに編集値、その下に作用中の要因と実効値を表示します。LOCKの数字は1から数えたステップ番号です。

![TRACKER：K1だけをtouch。本文を動かさずARC＋値を表示。](manual/tracker-overlay.png)

STEPのTRACKER表示では、ノブに触れると、そのノブのセルだけにARC＋値が表示され、選択行と本文の位置は動きません。ノブ名と現在値は常時表示されます。ノブを離して約1.2秒後にARCだけが閉じます。他のページでも同じ規則です。

STEPを短く再押下すると16 STEP／64 STEP／TRACKERを循環し、約400msの長押しで音符編集へ入ります。

### 文字・凡例・一時表示

画面下端には、各ノブの名前と現在値が上下に並びます。本文と凡例の間には常に余白があり、ノブに触れても本文は隠れません。触れたノブだけ名前の背景が反転し、円弧で値を示します。回している間は色が変わり、離して約1.2秒後に通常の表示に戻ります。空欄のノブには操作が割り当てられていません。右画面の入力メーターの左には4-Dの操作案内が表示されます。録音先や警告がある場合はそちらが優先されます。

PLAY中にCLIPまたはSCENEでNEXT BAR起動を予約すると、予約先と枠の進行が小節位置に合わせて表示され、切り替わると予約表示は消えます。

画面の一覧は[画面ギャラリー](manual/screens.html)にあります。

### アイコンの読み方

![全アイコン：実renderer・原寸14px。末尾3つだけ状態fillの例](manual/icons.png)

Top1–8は絵＋文字を読み、操作は従来と同じです。ENGINE＝音源選択、波形の線＝MODULATION、ディスク＝STORE/SAVE、戻る矢印付き箱＝RECALL、熱線付き箱＝BAKE。SETTINGSの7カテゴリも文字を残しています。パラメータ名・値・ファイル名はアイコン化していません。

左ヘッダーの小さい符号は左から次の意味です。

| 位置 | 意味・点灯条件 |
|---|---|
| 1 | 三角＝再生、四角＝停止、円＝録音。録音待機は円の輪郭、再生／録音中は塗り。文字badgeも併記 |
| 2 | 行＋矢印＝FOLLOW有効 |
| 3 | 南京錠＝Lock編集（SHIFT／保持step） |
| 4 | メトロノーム＝クリック有効 |
| 5 | 時計＝外部Clock follower設定。同期精度を保証する表示ではない |
| 6 | 縦Strip＋形＝PERFORM／PITCH／MOD／NOTES。現在の割当てを形でも区別 |

右ヘッダー先頭とENGINE一覧の印は音源familyです。全5テーマで形と意味は同じで、色だけでは判断しません。

![TRACKER：K1とK6の同時touch](manual/tracker-multitouch-overlay.png)

### 可視化の読み方

**どこまで音が変わるか**を見るには、MODULATION で K4 PRESSURE DEPTH を動かします。点線は LFO の1周期、実線はカットオフの変化、帯はパッドを押し込んだときの変化幅です。

![LFO とパッド圧で動くカットオフの範囲](manual/modulation-sync.png)

**どれだけ圧縮しているか**を見るには、FX → MASTER COMP で左の検出レベルとしきい値を比較します。GAIN REDUCTION は実際の圧縮量です。右の曲線は MAKEUP と MIX を適用する前の設定を示します。

![しきい値、圧縮量と入出力特性](manual/compressor.png)

**残響の長さ**は [SEND FX](manual/effects-page-0.png) で確認できます。左はディレイの反復位置を拍で示します。右は低域と 8 kHz が 60 dB 減衰するまでの推定時間です。DAMP を上げると高域の残響が短くなります。

| 表示 | 何を描いているか／操作例 |
|---|---|
| Scope | PCMまたは解析済みWAV peakの塗り波形。SYNTH通常音源、SAMPLER、FILES試聴、録音入力で共通。FILESの細い下段は実Cue音声、縦線は実試聴位置。素材peakは440列で停止・再解析中も残る。同じ素材の最終完了波形だけを保持する |
| Spectrum | TEXTURE／RESONATOR等のpost-fader音声の実FFT。48kHz時は512点＝約10.7ms、mono `(L+R)/2`。TEXTUREのFreezeと品質もcaptionに表示。粒子位置やstereo全体のpeakを表す図ではない |
| Bars | ADDITIVEのrecipe最大部分音を1とした相対成分×実envelope。停止時はNORMALIZED HARMONIC RECIPE。FXのVOCODERは16実followerで、入力が消えると減衰。Pad個別routeの未公開値はFOLLOWERS NOT PUBLISHEDと表示 |
| Ring | PERFORM → AUDIO/LOOPERの実再生位置、記録区間と入力level。内側はUndoへ保持した前take。追録はWAVへ混ぜて保存され、独立layer数の表示ではない。位置系Live FXにも実位相を表示 |
| Curve | WAVETABLEは実テーブル資産の波形模型とscan範囲の帯/実位置、ENVELOPEのADSR模型に実level、PERFORMのMorphにA/B間の実位置。DELAY／REVERBは設定から計算した減衰模型 |
| Response | TONE／Filterや各Insertの設定から計算した応答模型。薄いFFTは実音声。COMPRESSORは実detectorとGRを重ね、Chainは実際のTone→Comp→Insert 1→Insert 2順とactivityを示す |

`MODEL`／`RECIPE`は設定の説明、`LIVE PCM`／`MEASURED FFT`／`ACTUAL`は取得したデータです。FFTが未取得ならその旨を表示します。無音では表示も静まり、CPUが混雑した場合は可視化の更新を間引きます。音声品質や音数をこの表示のために落としません。入力sourceを切り替えた直後は古いsourceの結果を使いません。

![ADDITIVEの共通値行と倍音表示](manual/engine-21-page-0.png)

無音時の PLAITS は前後のモデルと発音コストを表示します。[WEST COAST](manual/synth-folder.png) では波形の折り返しと LPG の減衰を確認できます。Scope に音が入ると、実際の PCM 波形に切り替わります。

### 操作文法

左Top1–4は同じ対象の面・範囲、右Top5–8は処理と出口です。FILES／PROJECTの文書操作は既存位置を維持する例外です。Layerの左Top3 USE CHILD／Top4 REMOVEも、面固有ページの無い枠で面内操作を行う例外です。音色一覧PRESETS／KITSは左Topが絞り込み・選択、右TopがPREVIEW／LOAD／FILES／BACK。ENGINEは右Top5 DEFAULT SOUND／Top8 BACK、4-D押下で音色一覧へ降ります。確認はTop1 CONFIRM／Top2 CANCEL、4-D押下／左も同じ役割です。名前入力は全保存先で共通です。両ページボタンを約400ms同時に押すとHOME／RETURNします。

Track選択は、対象Trackのボタン（A–H）を押します。SHIFTを押しながら選ぶと上層を保持したまま対象を切り替えます。MUTE／SOLO／SELECTを押しながらTrackを選ぶと、その操作の対象として指定します。Trackを長押しすると一時表示（Peek）になり、離すと元の画面と元のTrackに戻ります。CHANNELのGroup系ではA–Hがbus選択です。

SHIFT+RESTARTは小節頭での再開を予約し、RESTART単独は即時に再開します。

GENERATEは物理VARIATIONから入り、RHYTHM／ACCUM／GROOVE／LANES・ARPでノートrecipeを生成します。Top4を再押下してLANES／ARPを往復します。PERFORMは左Top1 A/B MORPH、Top2 MACROS、Top3 GESTURE、Top4 MUTATION。Mutationは既存ノートの変異量・seedを扱い、右Top5 GENERATE／Top6 COMMIT、SHIFTでFREEZE／REVERT。Top6でVOCODER、Top7でLIVE FX、Top8でLOOPER、SHIFT+Top8でLIVE TOOLSを開きます。

SETTINGSは左Topの3分類＋Top4 MORE、または4-D左右で7分類。上下で行を選び、K1だけでその値を編集します。4-D押下後の回転でも編集可能。SYSTEMのSPACE UNITはDATA容量表示のGiB／MiB切替です。AUDIO Top5 ROUTING、MIDI Top6 MIDI ROUTES、SYSTEM Top7 DIAGNOSTICS／Top8 UPDATEが関連出口です。DIAGNOSTICSはUSB／HID／AUDIO／MIDI／LOGが同時に見える単一監視画面です。

SYNTH の内蔵音源では 4-D を押すたびに右画面が音源固有の表示、出力波形、スペクトラムの順に切り替わります。波形とスペクトラムは選択トラックのフェーダー後のモノ信号です。小さい波形は表示だけ最大16倍に拡大します。縦軸はフルスケールに対する振幅、PEAK は元信号の dBFS 値です。上向きのゼロ交差に合わせて256サンプル（48 kHz で約5.33 ms）を表示します。左画面で連続値のノブに触れ、微調整の案内が出たら、触れたまま 4-D を回すと通常の1/10刻みで編集できます。FM6 は各オペレーターの倍率とデチューン、PHASE DIST は基本波形の1周期、FORMANT は母音の基準周波数 F1・F2 を表示します。

チャンネル構成はLEVEL／PAN／CUTOFF／DRIVE／DELAY SEND／CRUSH／LFO DEPTH／LFO HZの順で、MIXER・SYNTH TONE・Morph/Gestureに共通です。SYNTH GENERATORは音源の宣言値をK1から配置し、TEMPO等の文脈値を混ぜません。DrumKit COREは子Pad選択型でK1 PAD、楽器型のPAD MODEではK1 TEMPO、Pad選択はSELECT＋Padか4-Dです。ノブに触れたままERASEを押すと初期値へ戻ります。PANは低速で回すと中央へ吸着します。

FILESのK7はAUDITION LEVEL、K8はFAV FILTER。試聴の開始停止とFAVORITE登録はTopです。COLLECTはPROJECTのTop5です。PROJECTは4-DでPROJECT FILES／STORE POOL／RECALL POOLを選択し押込み、登録先poolはK4 POOL SLOTで指定します。SAMPLERの左は波形作業面、右は再生の姿と値です。通常Top5 AUTO CHOP／WAVE面STRETCH、Top6 MAP PADS、Top7 FILES、Top8 LOOP TAKE。SHIFTはTop5録音／Top6試聴／Top7 source録音、Top8は通常CHOP STEPS、WAVE面FILE LOOP、ZONES面CLEAR ZONES。置換・削除は確認を通ります。

画像は[全画面索引](manual/screens.html)、ノブ割当ての一覧は[生成表](manual/controls.tsv)を参照してください。

### 色・ピーク・サンプルの読み方

PADのトラック名の上にある帯とMIXERのメーター本体は音源の種類を示します。左下がパッド1、右上が16です。トラック選択中のSELECTを離すと元の表示に戻ります。[トラックの色と配置](track-kind-colour.md)を参照してください。

MIXERは動くバーに加え、到達した最上段を緑の印で約1秒保持し、その後9dB/秒で下げます。右側の`Peak … dBFS`は同じ保持値です。PANは別の行、メーター上端の小さい目盛りは0dBFSです。

SamplerのSYNTH GENERATOR右は、無音でも発音中でも保存した素材の波形です。範囲外は暗くし、`START`／`END`と現在位置を重ね、`SPEED`は数値で示します。SAMPLING → TRIMでK1 START／K2 ENDに触れると対応markerとラベルがaccentになります。同じ素材の再解析中も直前の波形を残します。別素材の初回解析中は前の素材を表示せず、ANALYZINGを表示します。TONE／TRIMの明示的なページ切替ではフィルタや包絡を表示します。

![Sampler sourceの実renderer画像](manual/sampler-source-idle.png)

![START編集の実renderer画像](manual/sampler-start-marker.png)

### ステップのSLIDE／ACCENT

STEPで4-Dノブを回して対象stepを選びます。SHIFTを押しながら**K3 ACCENT**または**K4 SLIDE**を右へ回すとON、左へ回すとOFF。通常のK3 VELOCITY／K4 GATEと、Topのページ選択／COPY STEP／PASTE STEP／UNDO／REDOはそのまま使えます。padを保持している間は従来の音色lock編集が優先されるので、属性を変えるときはpadを離してください。

![STEP属性と操作凡例](manual/step-attributes-shift.png)

TRACKERへはSTEP再押下の表示循環、またはSHIFT＋Top4の表示切替で進みます。4-Dノブで行、左右でTrackを選び、同じSHIFT＋K3／K4で編集します。三角の印がACCENT、折れ曲がる線がSLIDEです。16/64-step gridにも同じ意味の印が出ます。disabledのstepにも属性は保持できますが、印は減光され発音はしません。Drum Kitのpad laneにはこの操作を追加していません。

![TRACKERの属性](manual/tracker-attributes.png)

SLIDEは滑り込む先のstepへ付けます。同じACID BASS、POLY SAWまたはFMの単音が前から続く場合、前のGATEが短くても次の到着までつなぎ、envelopeと発振位相を保って80msで音程を移します。最初の音、前のgateが切れた後、和音／arp／ratchet／Layer、別音源・別SOUND LOCKへ移る場合は通常発音です。ACID BASSではGATEを開いている間は音量が持続し、DECAYでフィルターが閉じる速さを調整できます。SLIDEはその途中の明るさから次の音へつなぎます。ACCENTを付けると音量とカットオフが上がり、フィルターエンベロープは通常の2倍の速さで減衰します。VELOCITY値は変えません。他音源ではACCENTの音への効果はなく、データと印は保存します。MIDI OUT／SMFへ自動pitch bendやaccentのvelocity変換は出しません。

保存はPROJECT → SAVE／SAVE ASの通常操作です。MGXC13／PSEQ4で属性を保持し、旧MGXC12以前は移行せず拒否します。


---

## 設定

### 明るさ・パッド感度・設定保持

![DISPLAY：ソフトウェア画素強度とpixel order。](manual/settings-display.png)

![PAD：ベロシティカーブ。](manual/settings-pad.png)

**SETTINGS → PAD** でパッド9〜16を叩くと、音を出さずに打鍵を試せます。`RAW` は打鍵時の強さ、`VEL` は現在のカーブでのベロシティ、`PRESS` は打鍵後の圧力です。指を離しても打点は残るので、同じ強さでカーブを比較できます。FIXED VELが有効ならVELは127です。

![SYSTEM：DATA空き容量。値は表示例。](manual/settings-system.png)

1. SETTINGS → DISPLAYのSCREEN LEVELで画面の明るさを変更します。これは画素強度で、バックライト制御ではありません。設定は次回起動後も保持されます。
2. LIGHTSのK1 LED LEVELをLow／Medium／Highに変更します。消灯は消灯のまま、待機中の点滅と演奏状態を区別できます。
3. PADのK1 VELOCITYをLinear／Soft／Hardに変えると、弱打と強打の反応が変わります。FIXED VELでは一定の強さになります。
4. SYSTEMでDATA FREEが表示されます。設定変更後の保存待ち表示が消えれば保存完了です。本体設定は曲を切り替えても維持されます。

### 入力ゲイン・チューナー

![AUDIO：入力ゲイン・L/Rレベル・チューナー。入力のない状態。](manual/settings-audio.png)

![AUDIO：ノブ操作中も音名・入力レベルを表示。](manual/settings-audio-overlay.png)

1. SETTINGS → AUDIO。K1 INPUT GAINはデジタル−24〜+24 dB。外部入力を接続するとL/Rのメーターで確認できます。録音・monitor経路にも適用されます。
2. 4-D上下でTUNER INPUTを選び、K1でL／R／L+Rを選びます。安定した単音で音名・Hz・セントが表示されます。無音では音名は出ません。基準A4=440 Hz、単音40–1200 Hz。
3. 別ページでもheaderにINゲインとL/Rメーターが表示されます。赤表示のときはゲインを下げてください。チューナーを開くだけではmonitorは有効になりません。

### MIDI Local Control

![MIDI：Local ControlとMultitimbralを同じ設定ページに集約。](manual/settings-midi.png)

1. SETTINGS → MIDIのK1 LOCAL CONTROLをOff。本体Pad／Keyboard／ChordsはTrackのMIDI channelへ送信する。Kitの送信noteは36+pad（pad1=36）。
2. OUT→INループやDAW echoがない状態では内部発音が止まり、外部受信とシーケンサーは鳴ります。OFF中でも外部から戻ったノートは発音します。
3. Pad保持中に切り替えても音は残りません。Onに戻すと本体演奏ができます。設定は曲と別に保存されます。

### ネットワークMIDI

1. PiのEthernetをDHCPのあるネットワークに接続します。SETTINGS → MIDIで4-D上下でNETWORK MIDIを選び、K1でOnにします。右画面は`Waiting for DHCP`のあと、アドレスとポート（例：`192.168.1.20:5004 / 0 hosts`）を表示します。
2. コンピューター側で`YADOKARI`に接続します。macOSはAudio MIDI設定 → MIDIネットワーク設定、WindowsはrtpMIDI、Linuxはrtpmididを使います。macOSではセッションの接続許可（**Who may connect to me**）を*Anyone*にします。こうすると、大きなファイルの検証中などにmacOSが切断したセッションも自動で戻ります。*Directory entries*でも接続できますが、macOSが自分でセッションを切断したあとは、少なくとも7分間YADOKARIからの招待を拒否します。*No one*のままでは、YADOKARIからのノートがアプリケーションに届きません。同時に4台まで接続できます。YADOKARIは接続したホストを記憶し、Piの再起動後や接続がタイムアウトしたあとに、そのホストを再び招待します。コンピューター側で切断したホストは、もう一度接続するまで切断されたままです。ホストからのノートやコントローラーはDIN入力と同じようにTrackを鳴らし、AUTO／MIDIのK8 `SLAVE CLOCK`はホストのClockに従います。MK3 MIDI OUTへ送る内容はすべて接続中のホストにも送られます。
3. NET LATENCY（0–50 ms、既定5）は、混んだネットワークで少しの遅延と引き換えにタイミングを安定させます。演奏中に接続が切れると、鳴っているノートは約3秒以内に解放されます（Pi側のケーブルを抜いた場合はすぐに）。NETWORK MIDIをOffにするとセッションを終了し、そのノートを解放します。Ethernetは再起動まで有効のままです。どちらの設定も曲と別に保存されます。詳しくは[ハードウェア](hardware.md#network-midi)。


---

## ファイル・接続・起動

### DATAとファイルの整理

保存が中断して完全な `X.mgxs.tmp` だけが残った曲は、FILESで `X.mgxs` と表示され、通常どおりOPENできます。開くだけではカード上のファイルは変更されません。同名の正本があれば一覧には正本が1件だけ表示されます。

保存先とDATAの構成は[DATAとコンテンツの配置](data-content.md)を参照してください。新規保存は曲`.mgxs`・Kit`.mgxk`・Preset`.mgxp`で、FILESでは内部種別をSONG／KIT／PATCHで表示します。

長い音源名・サンプル名は枠内で横スクロールします。先頭と末尾を各1.2秒保持し、28px/秒で往復。音源選択のK2も省略せず表示します。更新画面にもSETTINGSの現在のテーマとpixel orderを適用し、CANCEL後は通常画面全体を描き直します。

### Ethernetでファイルを追加・持ち出す

PiとPCをDHCPのある同じ有線ネットワークに接続します。**SETTINGS → SYSTEM → Top5 FILE TRANSFER**を開き、既定のETHERNETを選んだまま**Top5 START**を押します。転送中は演奏が一時停止します。

1. PCのブラウザで画面のADDRESSを開きます。
2. ブラウザの **Connection code** へ本体のcodeを入力し **Connect**。**Songs／Presets／Kits／Samples／SoundFonts／MIDI／Recordings** から棚を選びます。空き容量と一覧を確認します。
3. **Add / replace files** またはdrag＆dropで追加します。保存先は内容から自動決定します。MGXの名前の拡張子が誤っていても内部種別で判定します。大きなSF2は進捗を表示し、**Cancel** で中止できます。最大1GiB、受付は`.mgxs/.mgxk/.mgxp/.wav/.mid/.syx/.sf2/.ipa`のみ。`.syx`はDX7の32音色バンクを32個のPresetファイルに展開し、poolへ自動登録しません。
4. 一覧の **Download** で持ち出し、**Delete** → 確認で削除します。現在開いている曲と宣言済み素材は削除できません。同名アップロードは長さ・SHA256・内容種別の検証後に置換します。現在曲とその参照素材は上書きも拒否します。
5. 実機の **Top6 FILES** で転送を終了してFILESへ移ります。曲は **PROJECTS** に入り、選択して **OPEN** します。**Top8 CLOSE** でも終了でき、10分経過でも自動終了します。終了後はHTTPへ接続できません。演奏は **PLAY** で再開します。

COLLECTしたbundleはコンテナが`PROJECTS/project.mgxs`または`PRESETS/preset.mgxp`、素材が同じbundleの`ASSETS/SAMPLES`／`ASSETS/SOUNDFONTS`です。コンテナと必要素材を追加すると相対参照を維持できます。コンテナ単体を追加して素材が足りない場合、勝手に別の音で鳴らしません。同名の既存ファイルは置換されるため、別環境へ渡す場合も保存名を確認してください。

**Pi 4BのWi-Fiを使う場合**　[無線用ファイルの利用条件](../THIRD_PARTY_NOTICES.md)を確認し、Pi 4B用のファイルを導入済みのLinux PCにDATAボリュームをマウントします。パス、SSID、国コードは実際の環境に合わせてください。

```sh
python3 tools/update/wifi.py /media/user/DATA --ssid 'Studio' --country JP
```

表示された入力欄にWPA2パスワードを入力します。SDカードを安全に取り出し、Piを起動してFILE TRANSFERで **Top2 STATION → Top5 START** を押します。同じ信頼できるLAN上のPCで画面のアドレスと接続コードを使います。通信が切れたら画面を開いたままお待ちください。2秒、次は4秒の間隔で最大2回再接続します。READY に戻ったら表示中のアドレスにアクセスし、中断したファイルを再送します。**Top8 CLOSE** で無線を停止します。同じLANで次の転送を始めるときは、STATIONを開き直して新しい接続コードを使います。[接続の制約](known-limitations.md#connectivity)も確認してください。

COLLECTの素材コピーは短いindex／CRC名になります。長い名前のEXPORTフォルダは短縮＋識別hashになり、元の曲・音色・素材のファイル名は保持します。実際の出力先は完了表示で確認します。

### USB-C転送

DATA直下に `REMOTE.ON` を置いて起動し、PCをPiのUSB-Cにつなぎます。リポジトリから `python3 tools/files/usb_files.py start` を実行し、同じツールの `status` で `usb_files=1` を確認します。続けて `--session list projects` で一覧、`--session put Song.mgxs` で送信、`--session get PROJECTS/Song.mgxs received.mgxs` で受信できます。最後に `stop` で終了します。USBでは本体画面の操作や接続コードの入力は不要です。画面を閉じる、USBを抜く、転送無通信が30秒続く場合も終了します。

Ethernet経由のブラウザ転送に加え、開発ホストは[USBファイルCLI](reference/usb-files.md)からSong／素材を直接転送できます。PUTは良品だけ同名を置換し、開いている曲と宣言参照素材は保護します。録音／ファイル処理中はBUSY。USBセッションが閉じた後、FILE → PROJECTSで転送した.mgxsをOPENします。

### 画面とパッドの色

**SETTINGS → DISPLAY** で4-Dを回してTHEMEを選び、K1を回します。画面の下線、選択したパッド、鍵盤のルート音が同じ系統の色に変わります。設定は本体に保存され、曲を替えても維持されます。

![5つのテーマと状態の色](manual/settings-theme.png)

| 見たいもの | 表示の意味 |
|---|---|
| 操作対象 | OCEAN（青・標準）、IRIS（紫）、BLOOM（ピンク）、CITRON（黄緑）、MONO（白）から選ぶ |
| 発音または再生 | 緑。STEPでは現在位置の上辺に表示 |
| 起動予約または警告 | アンバー。予約中は点滅 |
| 録音 | 赤。待機中は点滅、録音中は点灯 |

**SETTINGS → LIGHTS** でLED LEVELを選び、K1で明るさを調整します。MOTIONがOFFのときは点滅しません。MONOでも録音や再生の色は残ります。[5テーマの見本とLED凡例](led-behavior.md)

![パッドの状態と音源別の色](manual/settings-lights.png)

### 起動時の表示と標準データ

PCでSDイメージを復旧する前に、パーティションを含む**元のSDカード全体**をイメージファイルへバックアップし、その原本を保管してください。`tools/update/recover.py` にはこのバックアップを入力し、別名の新規イメージを出力先に指定します。DATAをそのまま写せる対応サイズは整数MiBの64～32768 MiB（32 GiB）です。手順は[更新・復旧ガイド](firmware-updates.md)にあります。

![起動スプラッシュ（右画面）](../assets/boot/splash-yadokari-480x272.png)

MK3のUSB列挙後、左画面は黒のまま、右画面にYADOKARIのスプラッシュ（ヤドカリのマークとワードマーク、VIBE GROOVEBOXのタグライン）を表示し、画面下部にはファームウェア自身が版数を重ねて表示します。初期化を終えると操作画面へ移ります。電源投入からUSB列挙までのNI標準画面はソフトウェアから変更できません。初回・更新直後などは標準データを照合するため、通常起動より時間が掛かります。通常は存在とサイズだけを確認します。編集中の内容はPROJECTSへ別名保存してください。

ライブラリの163音色は FILE → FACTORY → PRESETS → LIBRARY、24キットは FILE → FACTORY → KITS → LIBRARY から選択してLOADします。元のPRESETS/KITSは保持し、編集用として使えます。ファクトリー原本の復元と共有素材の扱いは[ライブラリ](factory-library.md)を参照してください。


---

## 制限について

機能の制限については[既知の制限](known-limitations.md)に集約しています。
