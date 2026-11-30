# Ro3ds tutorial

Ro3ds is a 3D block-world player and Studio for the Nintendo 3DS. Turn the 3D slider up for stereoscopic depth.

## 1. Build and install
1. Install devkitPro with the 3DS toolchain: `pacman -S 3ds-dev 3ds-lua`
   (if `3ds-lua` is not available, build Lua 5.4 into `portlibs/3ds`).
2. Unzip, then run `make` in the folder. This makes `ro3ds.3dsx`.
3. Copy `ro3ds.3dsx` to `sd:/3ds/` and launch it from the Homebrew Launcher.

## 2. First launch
You are asked for a username (3 to 20 letters, numbers or `_`). Tap **Type your name** or **Randomize**, then **Confirm**. It is saved to `sd:/3ds/ro3ds/user.txt`. Tap **Edit** on the main menu to change it later.

## 3. Playing
| Control | Action |
|---|---|
| Circle Pad | Walk |
| A | Jump |
| L / R or C-Stick | Turn the camera |
| START | Back to the menu |

## 4. Studio
| Control | Action |
|---|---|
| Circle Pad | Orbit camera |
| L / R | Zoom |
| A / B | Select next / previous part |
| D-pad | Move the selected part |
| X / Y | Raise / lower the selected part |

Buttons: Add part, Delete, Color, Size +/-, Anchor, Edit script, Run, New place, Save, Load, Back.
Run plays the place with your script. START stops and restores the place.

## 5. Lua
```lua
local p = Instance.new("Part")
p.Name = "Spinner"
p.Size = Vector3.new(4, 1, 4)
p.Color = Color3.fromRGB(255, 170, 0)
p.Anchored = true
p.Parent = workspace

local t = 0
while true do
  t = t + 0.1
  p.Position = Vector3.new(math.sin(t) * 10, 6, math.cos(t) * 10)
  wait(0.03)
end
```
Available: `print`, `wait`, `task.wait`, `Vector3.new`, `Color3.new`, `Color3.fromRGB`, `Instance.new("Part")`, `workspace`, `game.Players.LocalPlayer.Name`, and `part:Destroy()`.
Part properties: Name, Position, Size, Color, Anchored, Parent.
A script must call `wait()` in loops. After about 200000 instructions without it, the script is stopped.

## 6. Places (.rbxlx)
Save writes `sd:/3ds/ro3ds/places/<name>.rbxlx`. Import place and Load read `.rbxlx` (and `.rblxlx` as an alias). Only parts and one script are read. Position is read from the CFrame, rotation is ignored.
