// HALOGEN_FPS_MODE=auto|60|30: the engine's 60/30 fps mode (docs/native-render.md "Cave test")
#pragma once

class PS2Runtime;

namespace fpsmode
{
    // Unset or auto: nothing installed. 60/30: the mode is set before every engineFrameEnd.
    void install(PS2Runtime &runtime);
    // 0 = auto (the game's own logic), else 60 or 30
    int requested();
    // Guest vblanks per engine frame in the current mode: 2 in the 30 fps mode, else 1
    int vblanksPerFrame();
}
