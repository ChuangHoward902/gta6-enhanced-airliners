# Enhanced Airliners

A crash overhaul for the airliners of GTA VI (Xbox build 1.0.2.1) on PC: they burn, their roof burns open, they leave a wreck with a visible cabin, and the airport's fire brigade comes to put it out.

[中文說明在下面](#中文說明)

> [!WARNING]
> **This is only a test version.** GTA VI's aircraft system is very limited: airliners are barely simulated, they were never made to break open or to burn for minutes, and the game offers mods very little to change that. Many things I wanted were very hard to do, or could not be done at all.
>
> **Expect bugs, possibly many of them.** Aircraft may behave strangely, parts may look wrong, and the frame rate drops around a crash. Save your game first, and please report what you see.

<p align="center"><img src="pictures/1-nose.jpg" alt="An airliner with its nose up, large flames behind it and the ground torn open in front" width="900"></p>

<p align="center"><img src="pictures/2-engines.jpg" alt="Three fire engines spraying a burning airliner from all sides" width="900"></p>

<p align="center"><img src="pictures/3-burning.jpg" alt="A burning airliner beside the runway with thick black smoke" width="900"></p>

<p align="center"><img src="pictures/4-passengers.jpg" alt="Passengers sitting in the cabin of a 747" width="900"></p>

## Download

**[EnhancedAirliners-1.0.zip](https://github.com/ChuangHoward902/gta6-enhanced-airliners/releases/download/v1.0/EnhancedAirliners-1.0.zip)**: the plugin, a short readme and the licences. The checksums are in [SHA256SUMS.txt](download/SHA256SUMS.txt).

## Features

### The crash

- **Fire instead of one bang**: the game's own crash is a small fireball and a clean white hull. Here the aircraft burns for minutes, with large flames and thick black smoke, and stays as a wreck.
- **Openings in the roof**: the fire burns two openings into an airliner's roof, one into a small jet's. The edges are charred, you can see the seats, and you can jump in.
- **Shot down or crashed**: an aircraft that falls out of the sky blows up on the ground and has all its openings at once.
- **Hit on the ground**: it burns step by step. First there is fire inside the cabin, behind the windows, then the first opening, then the second.
- **Hit in an engine**: the engine burns, the fire spreads to the wheels, the landing gear gives way, the aircraft leans over, and then the roof opens.
- **Only what is hit comes off**: a rocket takes off the part it hits. Only one into the middle of the hull sets the whole aircraft on fire.
- **Fire from the cockpit** comes out through the windscreen.
- **Heavy wrecks**: hull, wings and wheels no longer fly about like empty cans.

### The ground

- **The ground gives way**: where an aircraft comes down on the flat ground of the airport, it leaves a hollow along its path that you can walk into, and it loses its wheels.
- **Debris**: luggage and scrap lie around the wreck, and some of it burns.

### The airport

- **Fire brigade**: up to five fire engines and two ambulances come, spray with their own water cannons, put the fire out in about two minutes and leave when all of it is out. For the first fire they drive over from the airport's own station. When another one breaks out, or you are too far from the station, they come from close at hand.
- **The wreck stays** after they have left.
- **Passengers**: people sit in the cabin of a 747 near you, 40 by default, up to 100. They are away while you fly it yourself.
- **Traffic waits**: aircraft stop when another one blocks the way, instead of driving into it. One that is about to land on a blocked runway goes around.

### Settings

- **A menu of its own** on **Delete** (controller: RB + D-pad Down), in English and Traditional Chinese.
- **The crash**: the speed at which it blows up, only what is hit comes off, openings in the roof, dented hull and wings (off by default), breaking in pieces (off by default), hollows in the ground, harm to others, camera shake.
- **The fire**: size of fire and smoke, size of the fireballs, how long a wreck burns, how long until it blows up where no fire brigade comes.
- **The airport**: fire brigade on or off, number of passengers.
- **Together with Enhanced Gore**: the menu is made to be shared with a later version of [Enhanced Gore](https://github.com/ChuangHoward902/gta6-enhanced-gore). With the present 1.5.1, this menu opens with **End** instead, as both use Delete.

<p align="center"><img src="pictures/menu.jpg" alt="The menu of Enhanced Airliners" width="720"></p>

## Limits

- **Airliners and small jets only.** Helicopters are left as they are. Fighter jets keep the game's own explosion, without openings.
- **The hull stays in one piece.** You can let it break apart in the menu, but then the cabin inside is gone.
- **The openings can come late**: when an aircraft crashes far away and you walk up to it, its roof looks closed for some seconds, until the game has loaded the finer model.
- **Hollows in the ground only on the airport's flat ground**, nowhere else.
- **The fire brigade comes only at the airport.** Elsewhere the wreck burns until it goes out by itself.
- **Passengers only in the 747.**
- **The wind moves the flames**, so on a windy day they may not cover the openings.
- **It costs frames**: large fires, smoke and many passengers most of all. All of them can be turned down.
- **The game may close** now and then because the graphics driver resets. This happens on my PC without the mod too, and I have not found the cause.
- **Single-player only.**

## Tested on

- **LarpMoreBetter 0.8.1** with ViceHook 0.33.0: this is where I play and where nearly all testing was done.
- **LarpMoreBetter 0.9.1**, the native version: works, but I tried it only briefly. When the 747 is blown up with a trainer's "explode vehicle" command there, its hull disappears. Crashing it is fine.
- **VISE 1.2.1** instead of ViceHook, on LarpMoreBetter: works, but tried only briefly as well.
- **Other launchers** (LARP, Darner, Tequila, VODKA): not tried.
- **One PC only**: Radeon RX 9070 XT, Ryzen 7 7800X3D, 64 GB DDR5-6000. NVIDIA and Intel cards have not been tried.

## What you need first

1. Your own copy of the game, Xbox build 1.0.2.1. It is not here, and neither is any file from it.
2. A launcher that already runs the game.
3. [ViceHook](https://github.com/0x000NULL/vicehook), the original one, or [VISE](https://github.com/letilav0/VISE).

## Installation

1. Close the game.
2. Put `EnhancedAirliners.asi` into the `mods` folder where `ViceHook.dll` is. With VISE, put it into the `plugins` folder beside `vise_core.dll` instead.
3. Start the game and press **Delete**. The menu of Enhanced Airliners should open.

Settings are kept in `EnhancedAirliners.ini` beside the plugin. To remove the mod, delete `EnhancedAirliners.asi` and `EnhancedAirliners.ini`. No game files are changed.

## Changelog

**1.0**

- First version

## Building

`source\build.bat` with Visual Studio 2022 or newer (C++ desktop tools) makes `source\build\EnhancedAirliners.asi`.

## Credits and licences

- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich, MIT. The names in its headers are from the GTA VI NativeDB of ScriptHook VI, CC BY 4.0.

**Enhanced Airliners is free to use, share and change with credit, but not to sell**: [PolyForm Noncommercial License 1.0.0](LICENSE.md). What comes from ViceHook stays under MIT. The full texts are in [licences](licences).

Please report problems here, not to those projects. Not affiliated with Rockstar Games or Take-Two.

---

# 中文說明

GTA VI（Xbox 版 1.0.2.1）的客機墜毀增強模組：客機會燃燒、機頂會燒穿、留下看得到客艙的殘骸，機場消防隊也會過來滅火。

> [!WARNING]
> **這只是測試版。** GTA VI 的飛機系統很有限：客機幾乎沒有真正的物理模擬，本來就不是做來燒穿或燒好幾分鐘的，遊戲能讓模組改的地方也很少。很多我想做的東西很難實現，有些根本做不到。
>
> **可能會有很多 BUG。** 飛機可能會有奇怪的動作，外觀可能會出錯，墜毀附近 fps 也會下降。請先存檔，看到問題歡迎回報。

## 下載

**[EnhancedAirliners-1.0.zip](https://github.com/ChuangHoward902/gta6-enhanced-airliners/releases/download/v1.0/EnhancedAirliners-1.0.zip)**：外掛、簡短說明和授權條款。

## 功能

### 墜毀

- **不再是「砰」一下就沒了**：遊戲原本只有小火球和乾淨的白色機身。現在飛機會燒好幾分鐘，有大火和濃濃的黑煙，最後留下殘骸。
- **機頂燒穿**：客機會燒出兩個洞，小型噴射機一個。洞口邊緣燒焦，看得到座位，也可以跳進去。
- **被打下來或墜毀**：從空中掉下來的飛機會在落地時爆炸，所有的洞一次打開。
- **在地面被擊中**：會一步一步燒。先是客艙裡起火，從窗戶看得到，再開第一個洞，然後第二個。
- **打中引擎**：引擎先燒，火延燒到輪子，起落架斷掉，飛機傾斜，然後機頂才打開。
- **打哪裡掉哪裡**：火箭打到哪個部位，就掉哪個部位。打中機身中間，整架才會燒起來。
- **駕駛艙的火** 會從擋風玻璃竄出來。
- **殘骸有重量**：機身、機翼和輪子不會再像空罐子一樣亂飛。

### 地面

- **地面凹陷**：飛機摔在機場平地上，會沿路壓出能走進去的凹痕，輪子也會掉。
- **碎片**：殘骸旁邊會有行李和碎片，有些還在燒。

### 機場

- **消防隊**：最多 5 台消防車和 2 台救護車會過來，用車上自己的水砲，大約兩分鐘滅火，火全部熄滅才離開。第一場火由機場消防局開過來。又有另一場火，或你離消防局太遠時，會從近處趕來。
- **殘骸會留著**，他們離開後也在。
- **乘客**：你附近的 747 客艙裡會坐人，預設 40 人，最多 100 人。你自己開的時候會先消失。
- **其他飛機會等**：前面有飛機擋住時會停下來，不會一直撞上去。跑道被擋住時，準備降落的飛機會重飛。

### 設定

- **自己的選單**：按 **Delete**（手把：RB + 十字鍵下），有英文和繁體中文。
- **墜毀**：多快會爆炸、打哪裡掉哪裡、機頂開洞、機身機翼凹折（預設關）、斷成幾截（預設關）、地面凹陷、波及周圍、鏡頭震動。
- **火焰**：火和煙的大小、爆炸火球大小、殘骸燒多久、沒有消防隊的地方多久後爆炸。
- **機場**：消防隊開關、乘客人數。
- **和 Enhanced Gore 一起用**：選單以後可以和新版的 [Enhanced Gore](https://github.com/ChuangHoward902/gta6-enhanced-gore) 共用。現在的 1.5.1 也用 Delete，所以兩個一起裝時，這個選單改按 **End**。

## 模組限制

- **只有客機和小型噴射機。** 直升機完全不改。戰鬥機維持遊戲原本的爆炸，不會開洞。
- **機身不會斷。** 選單可以打開，但是裡面的客艙會消失。
- **洞可能晚一點才出現**：飛機在遠處墜毀，你走近時機頂會先看起來是完整的，等遊戲載入更細的模型後，過幾秒洞才出現。
- **地面凹陷只在機場的平地**，其他地方沒有。
- **消防隊只會到機場。** 其他地方會燒到自己熄滅。
- **只有 747 有乘客。**
- **火會被風吹**，風大的時候不一定蓋得住洞口。
- **會吃 fps**：最吃的是大火、濃煙和很多乘客，都可以調低。
- **遊戲偶爾會關掉**，因為顯示卡驅動重置。我的電腦沒裝這個模組時也會，還沒找到原因。
- **只能用在單人模式。**

## 測試過的環境

- **LarpMoreBetter 0.8.1**，ViceHook 0.33.0：我就是用這個玩，測試也幾乎都在這裡做。
- **LarpMoreBetter 0.9.1**（原生版）：可以用，但只簡單測過。在那裡用修改器的「引爆載具」炸 747，機身會消失。一般墜毀正常。
- **VISE 1.2.1** 代替 ViceHook，在 LarpMoreBetter 上：可以用，也只簡單測過。
- **其他啟動器**（LARP、Darner、Tequila、VODKA）：沒有試過。
- **只有一台電腦**：Radeon RX 9070 XT、Ryzen 7 7800X3D、64 GB DDR5-6000。NVIDIA 和 Intel 顯示卡沒有試過。

## 需要先有

1. 自己的遊戲，Xbox 版 1.0.2.1。這裡不提供任何遊戲檔案。
2. 已經能跑遊戲的啟動器。
3. [ViceHook](https://github.com/0x000NULL/vicehook) 原版，或 [VISE](https://github.com/letilav0/VISE)。

## 安裝

1. 關掉遊戲。
2. 把 `EnhancedAirliners.asi` 放進 `mods` 資料夾，就是 `ViceHook.dll` 在的那個。用 VISE 的話，改放進 `vise_core.dll` 旁邊的 `plugins` 資料夾。
3. 開遊戲，按 **Delete**，應該會打開 Enhanced Airliners 的選單。

設定存在外掛旁邊的 `EnhancedAirliners.ini`。要移除就刪掉 `EnhancedAirliners.asi` 和 `EnhancedAirliners.ini`，遊戲檔案都沒有改過。

## 更新紀錄

**1.0**

- 第一版

## 授權

**Enhanced Airliners 可以免費使用、分享和修改，請註明出處，但不能拿去賣**：[PolyForm Noncommercial License 1.0.0](LICENSE.md)。來自 ViceHook 的部分維持 MIT，完整條文在 [licences](licences)。

<p align="center"><img src="pictures/cat.jpg" alt="A tortoiseshell cat lying on a blue blanket, wide-eyed" width="360"></p>
