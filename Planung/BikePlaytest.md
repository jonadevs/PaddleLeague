# Bike playtest

Run [PlayBike.cmd](../PlayBike.cmd) from the project root after building PaddleLeagueEditor Win64 Development from the same revision. It starts Unreal in game mode and keeps this session's preferences under `Saved/BikePlaytest`. The launcher can also use a packaged Development build if the editor build is absent. In a regular launch, select **Garage → Bike → Equip** to ride with the usual menus. Network matches use Kestrel.

## First drive

1. Choose **Bike Free Play**. Steer through a figure eight around two boost pads. The bike banks into the turn. At speed, allow time to transfer weight when changing direction.
2. Drive straight just beside the ball. Hold **Powerslide** (Space or LB/L1) before steering toward the ball. The bike banks without asking the wheels to turn. Try the same approach upright and leaning away. Release the modifier to steer normally.
3. Press **F3** to see the collision box, speed, bank angle and ground contacts. Two suspension probes sit near each visible wheel. Three of the four have to touch to count as grounded.
4. Try possession (1), a dribble (2), a save (5) and a wall jump. Boost, jump and aerial controls keep their normal bindings.
5. Choose **Bike vs Car** for a duel against the orange bot. After a stock run, switch **Accel stock** to **Accel +10%** on the main menu and repeat the kickoff. Only forward ground throttle gets the bonus. Both runs use the same top speed, boost and ball impulse rules. The two prototype toggles reset when the game closes.

## What to watch for

- Does the visible shoulder tell you where contact will happen? The shell is a placeholder over a 125 × 48 × 60 cm collision box. The two tyres are visual.
- Can you switch from left to right without losing the ball? Automatic lean ramps up with speed. The manual target is available at rest. Maximum target lean is 35°.
- Does giving up powerslide feel worthwhile? Compare saves, changes of direction and recovering from a bad touch with the car.
- Keep an eye on side landings, the wall-to-ceiling transition, demolitions and respawns. A bot match is a handling check. Balance against another person still needs a networked version.

## Deciding after the playtest

The prototype asks one question: can you reach sideways for a ball while holding your line, then use that skill to beat a car in a duel?

- Keep manual lean if players can change a touch on purpose without changing their approach.
- If manual lean feels awkward, try automatic lean alone before adding more controls.
- If contacts feel wrong, check the F3 collision box before changing the handling.
- Leave finished art, a rider, special trails, wheelies, new modes and bike AI until the handling has earned another pass.

## Repeating the checks

Use `-game -Training -BikePrototype -UseFixedTimeStep -FPS=120` with `-ExecCmds="Automation RunTests PaddleLeague.Bike"` and `-TestExit="Automation Test Queue Empty"`. Add `-NullRHI` for physics only or `-BikeScreens -RenderOffscreen` for screenshots. With the prototype flag omitted, the bike test equips the bike through the Garage and checks that switching back restores the car hitbox. Run the existing reference, practice and duel filters with that flag omitted too.
