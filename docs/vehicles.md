# Vehicles: cars you can drive

A **vehicle** is a Model with wheels that the player can get into and drive. Cars sit on real springs, lean in corners, dip when braking, squat when speeding up, slide on ice, slow down in sand and drift with the handbrake.

## Adding a car

Open the **Insert** window and pick **Car** under **Vehicles and physics**. A ready-made car appears in front of the camera, facing the way you look: a body, a cabin, bumpers, lights and four wheels.

Or start a project from the **PHSX Test** template: two cars on a race track with a jump, cones, a wall of crates, sand and ice (see [Launcher](launcher.md#creating-a-project)).

## Driving

Walk up to a car: **E Drive** appears. Press **E** to get in.

| Key | |
|---|---|
| `W` | Gas. In reverse: brake. |
| `S` | Brake. Hold it when stopped to reverse. |
| `A` `D` | Steer |
| `Space` | Handbrake: locks the rear wheels, for sharp turns and drifts |
| `E` | Get out (next to the driver's door) |
| Mouse | Look around the car; the camera swings back behind it after a moment |

The camera follows behind the car and never goes through walls. The **speedometer** in the corner shows the speed in km/h, the gear and the engine speed, and **Skid** when the tires slide.

If a script sets `Controls.DefaultKeys = false`, **E** doesn't get in or out: use `car:Enter()` and `car:Exit()` from your own keys instead.

## Making your own vehicle

Any Model can be a vehicle:

1. Build the body from parts and add the wheels: **cylinders** turned on their side (Rotation Z = 90).
2. Name every wheel so the name contains **Wheel** ("Wheel FL", "Front wheel"…). The wheels toward **-Z** (the Model's front) steer.
3. Group everything as a **Model** (`Ctrl+G`), select it and tick **Vehicle** in Properties. Untick **Frozen**.

The biggest solid part that isn't a wheel is the **chassis**: the car leans and turns around it. Wheels don't collide with the ground like parts do: each wheel is a spring and a tire, which is what makes the car ride smoothly over bumps and curbs.

## Handling

Select the car: Properties shows the **Vehicle**, **Tires** and **Suspension** sections. Every value can also be changed by scripts while the game runs.

| Value | Default | What it does |
|---|---|---|
| **Driving** | Normal | **Normal**: easy to drive. Steering is gentler at speed, the car straightens itself out and doesn't roll over easily. **Simulation**: no help. The car slides, spins and rolls if you drive it badly. |
| **Mass kg** | 1400 | Heavier cars push things away and take longer to stop |
| **Power** | 0.40 | How hard the engine pulls, as a share of the car's weight. Higher = faster acceleration. |
| **Max km/h** | 170 | The air drag is set so the car reaches about this speed |
| **Gears** | 5 | The gearbox shifts by itself |
| **Drive front** | 0 | 0 = rear-wheel drive, 1 = front-wheel drive, 0.5 = all-wheel drive |
| **Brakes** | 0.9 | Braking strength |
| **Brakes front** | 0.6 | Share of braking on the front wheels |
| **Handbrake** | 0.8 | Strength of the handbrake on the rear wheels |
| **Steering** | 35° | How far the front wheels turn |
| **Grip** | 1.7 | Tire grip at the best slip angle. Higher = faster corners. |
| **Slide grip** | 1.4 | Tire grip when the tires slide. A big gap between Grip and Slide grip makes the car snappy when it starts to slide. |
| **Slip angle** | 10° | The angle at which the tires grip best. Small = sharp and nervous, big = soft and forgiving. |
| **Stiffness** | 0.8 | Spring stiffness. Low = soft, floaty and leans a lot; high = stiff like a race car. |
| **Damping** | 0.45 | How quickly the springs stop bouncing |
| **Travel m** | 0.25 | How far the wheels can move up and down |
| **Anti-roll** | 0.3 | Anti-roll bars: less leaning in corners |
| **Downforce** | 0 | Pushes the car down at speed for more grip |
| **Roll centre** | 0.2 | The height at which the tires push sideways. Lower = more leaning. |
| **Weight at** | 0, -0.2, 0 | Moves the center of mass (x, y, z). Lower = more stable; toward the back = more oversteer. |

### How the car works

- **Suspension**: every wheel is a spring with a damper under the car, found with a ray straight down. When the car brakes, the weight moves to the front springs (the nose dips); when it speeds up, to the rear; in a corner, to the outer wheels (the body leans). Anti-roll bars share the load between the left and right wheels.
- **Tires**: the grip grows with the slip angle up to **Slip angle**, then drops toward **Slide grip**. A tire with more weight on it grips more. A tire can't brake and turn at full strength at the same time (the friction circle): brake hard in a corner and the car runs wide.
- **Surfaces**: tires grip best on concrete and stone. On grass and sand they grip less and roll heavily (sand slows the car down a lot), and on ice they hardly grip at all.
- **Engine**: the drive force is spread over the gears; the gearbox shifts up near the top of each gear and down when the car slows. The air drag grows with the square of the speed.

## Scripts

A vehicle Model has these properties besides the usual ones:

| | Type | |
|---|---|---|
| `car.IsVehicle` | boolean | Read and set |
| `car.Speed` | number | km/h, negative when reversing. Read-only. |
| `car.Gear` | number | -1 = reverse. Read-only. |
| `car.RPM` | number | The engine speed, 0 to 1. Read-only. |
| `car.Skidding` | boolean | The tires slide. Read-only. |
| `car.Driver` | boolean | The player sits in it. Read-only. |
| `car.Throttle` | number | -1 to 1. Read what the car is told to do, or set it to drive the car from a script (a car without a driver). |
| `car.Steer` | number | -1 (left) to 1 (right) |
| `car.Brake` | number | 0 to 1 |
| `car.Handbrake` | boolean | |
| `car.Mass`, `car.DriveForce`, `car.TopSpeed`, `car.Gears`, `car.DriveBias`, `car.BrakeForce`, `car.BrakeBias`, `car.HandbrakeForce`, `car.SteeringLock`, `car.GripMax`, `car.GripMin`, `car.SlipAngle`, `car.SuspensionStiffness`, `car.SuspensionDamping`, `car.SuspensionTravel`, `car.AntiRoll`, `car.Downforce`, `car.RollCentre` | number | The handling values from the table above (in the same order: Mass kg, Power, Max km/h, Gears, Drive front, Brakes, Brakes front, Handbrake, Steering, Grip, Slide grip, Slip angle, Stiffness, Damping, Travel m, Anti-roll, Downforce, Roll centre) |
| `car.CenterOfMass` | vector | **Weight at** |
| `car.DrivingModel` | string | `"Normal"` or `"Simulation"` |

| Method | |
|---|---|
| `car:Enter()` | Puts the player in the driver's seat |
| `car:Exit()` | Lets the player out |

| Event | Fires |
|---|---|
| `car.Entered` | The player got in |
| `car.Exited` | The player got out |

```slc
-- a speed trap
local car = workspace["Car 1"]
every(0.2, function()
    if car.Driver and car.Speed > 120 then
        message("Slow down! " .. math.floor(car.Speed) .. " km/h", 1)
    end
end)
```

```slc
-- ice tires: less grip and a softer slide when the car drives onto the lake
local car = workspace["Car 1"]
workspace.Lake.Touched:Connect(function()
    car.GripMax = 0.6
    car.GripMin = 0.5
end)
```

```slc
-- a car that drives in circles by itself
local car = workspace.Taxi
car.Throttle = 0.5
car.Steer = 0.4
```

```slc
car.Entered:Connect(function() print("Let's go!") end)
car.Exited:Connect(function() print("Parked at " .. math.floor(car.Speed) .. " km/h") end)
```

## Moving a car with a script

Move or turn a whole car with `car:PivotTo(position)`, `car:PivotTo(position, rotation)` or `car.Rotation`, even while someone drives it: the car keeps its speed and lands where you put it. Moving every part yourself works too, as long as they all move together. `car.Velocity` sets its speed (m/s).

```slc
-- back to the start line, facing north, standing still
car:PivotTo(Vector(40, 1, 24), Vector(0, 0, 0))
car.Velocity = Vector(0, 0, 0)
```

## In the save file

A vehicle Model has a `vehicle` line with its handling values after its `frozen` line. See [Scene file format](scene-format.md).
