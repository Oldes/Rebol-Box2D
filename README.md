[![rebol-box2d](https://github.com/user-attachments/assets/fd27c817-7397-4209-9fda-b06cd6a2385c)](https://github.com/Oldes/Rebol-Box2D)
[![Rebol-Box2D CI](https://github.com/Oldes/Rebol-Box2D/actions/workflows/main.yml/badge.svg)](https://github.com/Oldes/Rebol-Box2D/actions/workflows/main.yml)
[![Gitter](https://badges.gitter.im/rebol3/community.svg)](https://app.gitter.im/#/room/#Rebol3:gitter.im)
[![Zulip](https://img.shields.io/badge/zulip-join_chat-brightgreen.svg)](https://rebol.zulipchat.com/)

# Rebol/Box2D

[Box2D](https://github.com/erincatto/box2d) (version 3.2) physics extension for [Rebol3](https://github.com/Oldes/Rebol3) (version 3.22.23 and newer).

## Usage
```rebol
b2: import box2d

world:  b2/world [gravity: 0x-10]
ground: b2/body world [position: 0x-1]            ;; static by default
b2/box ground 100x2

ball: b2/body world [type: 'dynamic position: 0x5]
b2/circle/with ball 0.5 [restitution: 0.6]

loop 60 [
	b2/step world 1.0 / 60
	print [ball/position ball/angle]
]
```
See [ci-test.r3](ci-test.r3) and [test/demo.r3](test/demo.r3) for more.

* Units are meters, kilograms and seconds. Moving objects should be from 0.1 to 10 meters large. All angles are in radians.
* Everything is a handle with fields. Names of the options used to make an object are names of its fields, so `b2/body world [angle: 1]` is the same as `body/angle: 1` later. Values of the options may be words, but not expressions (use `compose` or `reduce`).
* Handles do not have to be kept in variables: the world owns its bodies and joints, a body owns its shapes. Use `release` to remove any of them. Fields of an object which does not exist anymore are none.
* Any value may be stored in the `data` field of every handle.

## Events
Events of the last step are returned by `b2/events` as a flat block:

| Type                         | Values                                |
|------------------------------|---------------------------------------|
| `begin`, `end`               | shape-a shape-b                       |
| `hit`                        | shape-a shape-b point normal speed    |
| `sensor-begin`, `sensor-end` | sensor visitor                        |
| `move`                       | body position angle asleep            |
| `joint`                      | joint                                 |

```rebol
foreach [body position angle asleep] b2/events world 'move [...]
```
Shapes make only the `begin`, `end`, `hit` and sensor events which are enabled in their `contact-events`, `hit-events` and `sensor-events` fields.

## Drawing
`b2/draw` returns the world as commands of the draw dialect used by the [Blend2D](https://github.com/Siskin-framework/Rebol-Blend2D) and AGG extensions, in world units:
```rebol
commands: b2/draw world
image: b2d/draw 640x480 [
	fill 255.255.255 fill-all
	line-width 0.05  point-size 0.1
	translate 320x400  scale 20x-20 :commands     ;; 20 pixels per meter, y goes up
]
```

## Extension commands:


#### `version`
Native Box2D version

#### `world` `:options`
Creates a new simulation world
* `options` `[block! none!]` Initial values of the b2-world fields

#### `body` `:world` `:options`
Creates a new body in the world
* `world` `[handle!]` b2-world
* `options` `[block! none!]` Initial values of the b2-body fields

#### `box` `:body` `:size`
Adds a box to the body
* `body` `[handle!]` b2-body
* `size` `[pair!]` Full width and height
* `/at` Position on the body
* `center` `[pair!]`
* `/rotate` Rotation on the body
* `angle` `[integer! decimal!]`
* `/round` Extends the box with a rounded border
* `radius` `[integer! decimal!]`
* `/with` Shape properties
* `options` `[block!]` Initial values of the b2-shape fields

#### `circle` `:body` `:radius`
Adds a circle to the body
* `body` `[handle!]` b2-body
* `radius` `[integer! decimal!]`
* `/at` Position on the body
* `center` `[pair!]`
* `/with` Shape properties
* `options` `[block!]` Initial values of the b2-shape fields

#### `capsule` `:body` `:from` `:to` `:radius`
Adds a capsule (two half circles connected by a box) to the body
* `body` `[handle!]` b2-body
* `from` `[pair!]` Center of the first half circle
* `to` `[pair!]` Center of the second half circle
* `radius` `[integer! decimal!]`
* `/with` Shape properties
* `options` `[block!]` Initial values of the b2-shape fields

#### `segment` `:body` `:from` `:to`
Adds a line segment to the body
* `body` `[handle!]` b2-body
* `from` `[pair!]`
* `to` `[pair!]`
* `/with` Shape properties
* `options` `[block!]` Initial values of the b2-shape fields

#### `polygon` `:body` `:points`
Adds a convex polygon (the convex hull of the points) to the body
* `body` `[handle!]` b2-body
* `points` `[block! vector!]` 3 to 8 pairs, or a vector of x/y values
* `/round` Extends the polygon with a rounded border
* `radius` `[integer! decimal!]`
* `/with` Shape properties
* `options` `[block!]` Initial values of the b2-shape fields

#### `chain` `:body` `:points`
Adds a smooth chain of segments to the (static) body. It collides only from the right side, looking along the points, so a ground is made from the right to the left
* `body` `[handle!]` b2-body
* `points` `[block! vector!]` At least 2 pairs, or a vector of x/y values
* `/loop` Connects the last point with the first one (needs at least 3 points; counter-clockwise is solid)
* `/with` Chain properties
* `options` `[block!]` Initial values of the b2-chain fields

#### `joint` `:type` `:body-a` `:body-b` `:options`
Connects two bodies
* `type` `[word!]` distance, filter, motor, prismatic, revolute, weld or wheel
* `body-a` `[handle!]` b2-body
* `body-b` `[handle!]` b2-body
* `options` `[block! none!]` Initial values of the b2-joint fields, `anchor` (pair!) to set both anchors at once, and `axis` (pair!), the world direction in which a prismatic or a wheel joint moves (default 1x0). Default anchor is the position of the second body (of each body for a distance joint)

#### `step` `:world` `:time`
Advances the simulation. Returns the world
* `world` `[handle!]` b2-world
* `time` `[integer! decimal! time!]` Seconds; should be constant, usually 1.0 / 60
* `/substeps` More of them make the simulation more accurate, but slower
* `count` `[integer!]` Default is 4

#### `events` `:world` `:type`
Returns events of the last step as a flat block (its layout depends on the type). A shape or a chain which does not exist anymore is none
* `world` `[handle!]` b2-world
* `type` `[word!]` begin, end, hit, sensor-begin, sensor-end, move or joint
* `/into` Reuse a block instead of making a new one
* `out` `[block!]` Its content is replaced

#### `apply-force` `:body` `:force`
Applies a force to the body until the next step
* `body` `[handle!]` b2-body
* `force` `[pair!]` Force in newtons, in the world
* `/at` Not at the center of mass
* `point` `[pair!]` World position

#### `apply-torque` `:body` `:torque`
Applies a torque to the body until the next step
* `body` `[handle!]` b2-body
* `torque` `[integer! decimal!]`

#### `apply-impulse` `:body` `:impulse`
Changes the velocity of the body immediately
* `body` `[handle!]` b2-body
* `impulse` `[pair!]` Mass multiplied by the change of velocity
* `/at` Not at the center of mass
* `point` `[pair!]` World position

#### `apply-spin` `:body` `:impulse`
Changes the angular velocity of the body immediately
* `body` `[handle!]` b2-body
* `impulse` `[integer! decimal!]` Inertia multiplied by the change of angular velocity

#### `explode` `:world` `:position` `:radius` `:impulse`
Pushes bodies from a point
* `world` `[handle!]` b2-world
* `position` `[pair!]`
* `radius` `[integer! decimal!]` Distance with the full effect
* `impulse` `[integer! decimal!]` Impulse per unit of the shape's length facing the explosion; negative implodes
* `/falloff` Weakens the effect to zero beyond the radius
* `distance` `[integer! decimal!]`
* `/mask` Affects only some shapes
* `bits` `[integer!]` Categories of the affected shapes

#### `cast-ray` `:world` `:from` `:to`
Finds the closest shape hit by a ray. Returns block [shape point normal fraction] or none
* `world` `[handle!]` b2-world
* `from` `[pair!]`
* `to` `[pair!]`
* `/all` All hit shapes, from the closest one, as a flat block
* `/mask` Test only some shapes
* `bits` `[integer!]` Categories of the tested shapes

#### `overlap` `:world` `:from` `:to`
Returns block with shapes whose bounds overlap the given box
* `world` `[handle!]` b2-world
* `from` `[pair!]` Corner of the box
* `to` `[pair!]` Opposite corner of the box
* `/mask` Test only some shapes
* `bits` `[integer!]` Categories of the tested shapes

#### `shapes-at` `:world` `:point`
Returns block with shapes which contain the point
* `world` `[handle!]` b2-world
* `point` `[pair!]`
* `/mask` Test only some shapes
* `bits` `[integer!]` Categories of the tested shapes

#### `local-point` `:body` `:point`
Converts a world position to a position on the body
* `body` `[handle!]` b2-body
* `point` `[pair!]`

#### `world-point` `:body` `:point`
Converts a position on the body to a world position
* `body` `[handle!]` b2-body
* `point` `[pair!]`

#### `draw` `:world`
Returns the world as commands of the draw dialect (of the Blend2D and AGG extensions). These are in world units, so use `translate` and `scale` to fit an image, `line-width` and `point-size` to set the strokes.
* `world` `[handle!]` b2-world
* `/show` What to draw
* `what` `[block!]` Any of: shapes joints bounds contacts normals forces (default is [shapes joints])
* `/into` Reuse a block instead of making a new one
* `out` `[block!]` Its content is replaced

#### `init-draw` `:words`
Internal - gives words of the draw dialect to the `draw` command
* `words` `[block!]`


## Used handles and its getters / setters

#### __B2-WORLD__ - Simulation world. Keeps all its bodies and joints; releasing it destroys them

```rebol
;Refinement       Gets                Sets                          Description
/gravity          pair!               pair!                         "Gravity vector (default 0x-10)"
/sleeping         logic!              logic!                        "Whether bodies may fall asleep (default true)"
/continuous       logic!              logic!                        "Whether fast bodies are stopped from tunneling through static ones (default true)"
/bounce-threshold decimal!            [integer! decimal!]           "Collisions slower than this do not bounce (default 1.0)"
/hit-threshold    decimal!            [integer! decimal!]           "Collisions slower than this make no hit event (default 1.0)"
/max-speed        decimal!            [integer! decimal!]           "Maximum linear speed of bodies (default 400.0)"
/workers          integer!            none                          "Number of threads used by a step (default 1, at most 32). Can be set only as an option"
/bodies           block!              none                          "All bodies"
/joints           block!              none                          "All joints"
/bounds           [block! none!]      none                          "Two corners around all shapes, none when there are no shapes"
/awake-count      integer!            none                          "Number of awake bodies"
/contact-count    integer!            none                          "Number of contacts"
/step-time        time!               none                          "How long the last step took"
/data             any-type!           any-type!                     "User data"
```

#### __B2-BODY__ - Rigid body

```rebol
;Refinement       Gets                Sets                          Description
/type             word!               word!                         "static (default), kinematic or dynamic"
/position         pair!               pair!                         "World position of the body's origin; setting it wakes the body"
/angle            decimal!            [integer! decimal!]           "Rotation from -pi to pi; setting it wakes the body"
/linear-velocity  pair!               pair!                         "Velocity of the center of mass"
/angular-velocity decimal!            [integer! decimal!]           "Radians per second"
/linear-damping   decimal!            [integer! decimal!]           "Slows the movement down (default 0.0)"
/angular-damping  decimal!            [integer! decimal!]           "Slows the rotation down (default 0.0)"
/gravity-scale    decimal!            [integer! decimal!]           "Multiplier of the world's gravity (default 1.0)"
/mass             decimal!            none                          "Computed from the shapes and their densities"
/inertia          decimal!            none                          "Rotational inertia about the center of mass"
/center           pair!               none                          "World position of the center of mass"
/awake            logic!              logic!                        "Whether the body is being simulated"
/sleeping         logic!              logic!                        "Whether the body may fall asleep (default true)"
/sleep-threshold  decimal!            [integer! decimal!]           "Speed below which the body may fall asleep (default 0.05)"
/enabled          logic!              logic!                        "A disabled body does not move or collide (default true)"
/bullet           logic!              logic!                        "Continuous collision also with other moving bodies (default false)"
/fixed-rotation   logic!              logic!                        "The body does not rotate (default false)"
/bounds           [block! none!]      none                          "Two corners around the body's shapes, none without shapes"
/shapes           block!              none                          "Shapes and chains of the body"
/joints           block!              none                          "Joints attached to the body"
/touching         block!              none                          "Shapes (and chains) of other bodies touching this one"
/world            handle!             none                          "World of the body"
/data             any-type!           any-type!                     "User data"
```

#### __B2-SHAPE__ - Shape attached to a body

```rebol
;Refinement       Gets                Sets                          Description
/type             word!               none                          "circle, capsule, segment or polygon"
/body             handle!             none                          "Body of the shape"
/points           [block! none!]      none                          "Local points of a polygon, segment or capsule"
/center           [pair! none!]       none                          "Local center of a circle, centroid of a polygon"
/radius           decimal!            none                          "Radius of a circle, capsule or polygon's corners"
/density          decimal!            [integer! decimal!]           "Mass per square unit (default 1.0)"
/friction         decimal!            [integer! decimal!]           "Usually from 0.0 to 1.0 (default 0.6)"
/restitution      decimal!            [integer! decimal!]           "Bounciness, usually from 0.0 to 1.0 (default 0.0)"
/rolling          decimal!            [integer! decimal!]           "Rolling resistance, usually from 0.0 to 1.0 (default 0.0)"
/tangent-speed    decimal!            [integer! decimal!]           "Surface speed, for conveyor belts (default 0.0)"
/color            [tuple! none!]      [tuple! none!]                "Color used by `draw`, none for one by the body's state"
/category         integer!            integer!                      "Bits of the categories the shape is in (default 1)"
/mask             integer!            integer!                      "Bits of the categories the shape collides with (default all, -1)"
/group            integer!            integer!                      "Shapes of the same group always (positive) or never (negative) collide (default 0)"
/sensor           logic!              none                          "A sensor only detects overlaps. Can be set only as an option"
/contact-events   logic!              logic!                        "Whether `begin` and `end` events are made (default false)"
/hit-events       logic!              logic!                        "Whether `hit` events are made (default false)"
/sensor-events    logic!              logic!                        "Must be true for both, the sensor and its visitor (default false)"
/touching         block!              none                          "Shapes touching this one, or overlapping it when it is a sensor"
/bounds           block!              none                          "Two corners around the shape, in the world"
/data             any-type!           any-type!                     "User data"
```

#### __B2-CHAIN__ - Chain of one-sided segments attached to a body

```rebol
;Refinement       Gets                Sets                          Description
/body             handle!             none                          "Body of the chain"
/points           block!              none                          "Local points (the first one is repeated as the last in a loop)"
/friction         decimal!            [integer! decimal!]           "Usually from 0.0 to 1.0 (default 0.6)"
/restitution      decimal!            [integer! decimal!]           "Bounciness, usually from 0.0 to 1.0 (default 0.0)"
/color            [tuple! none!]      [tuple! none!]                "Color used by `draw`, none for one by the body's state"
/category         integer!            none                          "Bits of the categories the chain is in. Can be set only as an option"
/mask             integer!            none                          "Bits of the categories the chain collides with. Can be set only as an option"
/group            integer!            none                          "Collision group. Can be set only as an option"
/sensor-events    logic!              none                          "Whether sensors detect the chain. Can be set only as an option"
/data             any-type!           any-type!                     "User data"
```

#### __B2-JOINT__ - Joint between two bodies. Fields which the type of the joint does not have are none

```rebol
;Refinement       Gets                Sets                          Description
/type             word!               none                          "distance, filter, motor, prismatic, revolute, weld or wheel"
/body-a           handle!             none                          "The first body"
/body-b           handle!             none                          "The second body"
/anchor-a         pair!               pair!                         "World position of the joint on the first body"
/anchor-b         pair!               pair!                         "World position of the joint on the second body"
/collide          logic!              logic!                        "Whether the two bodies collide with each other (default false)"
/value            decimal!            none                          "Current length (distance), angle (revolute) or translation (prismatic)"
/speed            decimal!            none                          "Current speed (revolute, prismatic)"
/length           decimal!            [integer! decimal!]           "Rest length (distance; default is the initial distance of the anchors)"
/target           decimal!            [integer! decimal!]           "Angle (revolute) or translation (prismatic) of the relaxed spring"
/spring           logic!              logic!                        "Whether the spring is enabled (distance, prismatic, revolute, wheel)"
/hertz            decimal!            [integer! decimal!]           "Spring stiffness in cycles per second"
/damping          decimal!            [integer! decimal!]           "Spring damping ratio, 1.0 is critical damping"
/limit            logic!              logic!                        "Whether the limit is enabled (distance, prismatic, revolute, wheel)"
/lower            decimal!            [integer! decimal!]           "Lower limit; raises also the upper one when it would be below"
/upper            decimal!            [integer! decimal!]           "Upper limit; lowers also the lower one when it would be above"
/motor            logic!              logic!                        "Whether the motor is enabled (distance, prismatic, revolute, wheel)"
/motor-speed      decimal!            [integer! decimal!]           "Desired speed of the motor"
/max-motor        decimal!            [integer! decimal!]           "Maximum force (distance, prismatic) or torque (revolute, wheel) of the motor"
/linear-velocity  pair!               pair!                         "Desired relative velocity (motor)"
/angular-velocity decimal!            [integer! decimal!]           "Desired relative angular velocity (motor)"
/max-force        decimal!            [integer! decimal!]           "Maximum force used to reach the linear velocity (motor)"
/max-torque       decimal!            [integer! decimal!]           "Maximum torque used to reach the angular velocity (motor)"
/linear-hertz     decimal!            [integer! decimal!]           "Stiffness of the linear spring, 0 is rigid in a weld (weld, motor)"
/linear-damping   decimal!            [integer! decimal!]           "Damping ratio of the linear spring (weld, motor)"
/angular-hertz    decimal!            [integer! decimal!]           "Stiffness of the angular spring, 0 is rigid in a weld (weld, motor)"
/angular-damping  decimal!            [integer! decimal!]           "Damping ratio of the angular spring (weld, motor)"
/spring-force     decimal!            [integer! decimal!]           "Maximum force of the linear spring (motor)"
/spring-torque    decimal!            [integer! decimal!]           "Maximum torque of the angular spring (motor)"
/force            pair!               none                          "Current force used to hold the joint"
/torque           decimal!            none                          "Current torque used to hold the joint"
/force-threshold  decimal!            [integer! decimal!]           "Force above which `joint` events are made (default none are)"
/torque-threshold decimal!            [integer! decimal!]           "Torque above which `joint` events are made (default none are)"
/world            handle!             none                          "World of the joint"
/data             any-type!           any-type!                     "User data"
```


## Other extension values:
```rebol
;; An extension can make only words which are not bound, but the draw
;; dialects resolve a word where an optional argument may be, which is an
;; error for such a word. So `draw` uses copies of these, unset ones.
;; @@ Order is important - see DRAW_ words in the C code
draw-words: object [fill: pen: polygon: circle: line: point: none]
unset bind [fill pen polygon circle line point] draw-words
init-draw bind [fill pen polygon circle line point] draw-words
protect/hide 'draw-words
protect/hide 'init-draw
```
