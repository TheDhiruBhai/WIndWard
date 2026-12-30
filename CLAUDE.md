## Handover rules
- Status: HANDOVER.md. Design rules: GDD_SPEC.md. Grep by ID; never read the GDD PDF.
- After any feature is added, changed or removed, update its HANDOVER.md row, Change log and Next up before saying you are done.
- If my prompt gives a number or rule, use it over GDD_SPEC.md, which is the older design.
- Respect .claudeignore. Never invent a value the spec marks "Not specified"; flag it.

# Windward (UE 5.8, C++ module "Builder")
- Game rules live in Source/Builder/WindwardSimulation. UI calls its functions and never changes state directly.
- handover.md is the source of truth for feature status. Read only the rows you need.
- After adding or changing a feature, update its row (status, files, how tested, date) and add one Change log line. The task is not finished until this is done.
- Mark Done only if it compiled and was tested. Otherwise use Partial or Untested.
- No game numbers in logic: use UPROPERTY tuning values or Data Assets.
- New simulation state must be set in StartNewGame(), which both BeginPlay and ResetToStartingTown() call.
- Search first, then read only the matching lines. Do not read whole large files.
- Use Unreal MCP only for assets, levels and in-editor checks. Never open .uasset or .umap as text.
- Do not start Play through Unreal MCP, it froze the editor. Test headless, or ask me to press Play.
- Do not commit or push unless asked.
- Commit messages contain only the text I give. No Co-Authored-By line.

## Commands
Run from the repo root in Command Prompt. Close the Unreal Editor first.
- Build: `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" Development Win64 -Project="C:\Users\nsetu\WIndWard\Builder.uproject" -TargetType=Editor -Progress -NoEngineChanges -NoHotReloadFromIDE`
- Headless run: `.\ue.bat Scripts\test_unreal.py` (full log: `cc_logs\last.log`). This only checks that Unreal starts and Python runs; it does not test game rules.
- Game test (level `Ma`, no window, about 15 seconds): `"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Users\nsetu\WIndWard\Builder.uproject" /Game/Ma -game -nullrhi -nosound -unattended -nosplash -ExecCmds="WindwardSkip 6, ResetDemoTown, WindwardSkip 1, getall WindwardSimulation Buildings, quit" -abslog="C:\Users\nsetu\WIndWard\cc_logs\game_reset.log"`. Change the commands in `-ExecCmds` to test other things (`WindwardSkip 6` = skip 6 months, `WindwardTestTown` = build roads, zones and a turbine, `getall` = list every building). Then read the `Windward` lines in the log. For a fresh start to compare with, use `-ExecCmds="WindwardSkip 1, getall WindwardSimulation Buildings, quit"` and another log name.
- Economy test (48 months, about 15 seconds): `"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Users\nsetu\WIndWard\Builder.uproject" /Game/Ma -game -nullrhi -nosound -unattended -nosplash -ExecCmds="WindwardEconTest WindTest 1, quit" -abslog="C:\Users\nsetu\WIndWard\cc_logs\econ.log"`. Writes `Saved\EconTest\<Plan>_<Seed>.csv`, one row a month. Plans: `Nothing`, `WindTest` (add more in `GetEconPlans()`, CityPlayerController.cpp). Without a seed it uses the current `RandomSeed` (424242 at start; a seed you give stays set for later commands in the same run).
- Package (Windows, Development, 2 to 12 minutes, needs about 1 GB): `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="C:\Users\nsetu\WIndWard\Builder.uproject" -target=Builder -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="C:\Users\nsetu\WindwardBuild" -nodebuginfo -nop4 -unattended -utf8output`. Game: `C:\Users\nsetu\WindwardBuild\Windows\Builder.exe`. Never commit the build. An asset loaded by path in code must be in a folder under `DirectoriesToAlwaysCook` in Config/DefaultGame.ini.
- Release build: the Package command with `-clientconfig=Shipping` and `-archivedirectory="C:\Users\nsetu\WindwardRelease"`, then copy `Scripts\PlayWithDirectX12.bat` next to `Windows\Builder.exe`. Shipping has no console, no log and no debug drawing (`DrawDebug...`, `AddOnScreenDebugMessage`), so show things with the HUD or with components.
- Test the package: run `C:\Users\nsetu\WindwardBuild\Windows\Builder\Binaries\Win64\Builder.exe` with `-nullrhi -nosound -unattended -ExecCmds="WindwardEconTest OneTurbine 1, quit"` and compare `Windows\Builder\Saved\EconTest\OneTurbine_1.csv` with the editor's. Also start it once without `-nullrhi`, which hides graphics errors.
