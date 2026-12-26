Rebol [
	Title:   "Rebol/Box2D extension CI test"
	Needs:   3.22.23
	Purpose: {
		Exercises the extension's whole surface - worlds, bodies, shapes,
		joints, events, queries, drawing, lifetime of the handles, and the
		ways the commands can refuse a call.

		Usage:
			r3 ci-test.r3            ;; full run
			r3 ci-test.r3 --quick    ;; skips the stress tests

		Exits with 1 if any assertion failed, so it can gate CI.
	}
]

print ["Running test on Rebol build:" mold to-block system/build]
system/options/quiet: false
system/options/log/rebol: 4

if CI?: any [
	"true" = get-env "CI"
	"true" = get-env "GITHUB_ACTIONS"
	"true" = get-env "TRAVIS"
	"true" = get-env "CIRCLECI"
	"true" = get-env "GITLAB_CI"
][
	;; configure modules location for the CI test
	system/options/modules: dirize to-rebol-file any [
		get-env 'REBOL_MODULES_DIR
		what-dir
	]
]

;; Honour an explicit directory outside CI as well, so a local run can be
;; pointed at the build output without pretending to be a CI runner.
if all [not CI?  modules-dir: get-env 'REBOL_MODULES_DIR][
	system/options/modules: dirize to-rebol-file modules-dir
]

b2: import box2d

print as-yellow "Content of the module..."
? b2

;;=============================================================================
;; Minimal self-contained harness
;;=============================================================================

test-count: 0
fail-count: 0
skip-count: 0
failed: copy []

group: func ["Starts a named group of tests" name [string!]][
	print ajoin [lf as-yellow "== " as-yellow name]
]

;; NOTE: plain `func` with explicit locals - `function` would collect the
;; counter set-words as locals and the totals would never move.
;;
;; A test block must EVALUATE to true; anything else counts as a failure and
;; is printed as the detail, so a check can hand back a string saying what
;; went wrong. Never use `return` inside one - it would return from
;; `--test--` itself and the result would never be counted.
--test--: func [
	"Passes when the code block evaluates to true"
	name [string!]
	code [block!]
	/local result
][
	test-count: test-count + 1
	result: try code
	case [
		error? :result [
			fail-count: fail-count + 1
			append failed name
			print [as-red "[FAIL]" name]
			print [as-red "      " mold/flat :result]
		]
		:result = true [
			print [as-green "[ ok ]" name]
		]
		true [
			fail-count: fail-count + 1
			append failed name
			print [as-red "[FAIL]" name "=>" mold/flat/part :result 60]
		]
	]
	:result
]

--skip--: func ["Counts a test which cannot run here" name [string!]][
	skip-count: skip-count + 1
	print [as-purple "[skip]" name]
]

--rejects--: func [
	"Checks that the code is refused with an error"
	label [string!]
	code  [block!]
][
	--test-- ajoin [label " is refused"] compose/only [error? try (code)]
]

summary: does [
	print ajoin [lf as-yellow "-----------------------------------------------------------------------------"]
	print [
		"tests:" test-count
		as-green ajoin ["passed: " test-count - fail-count - skip-count]
		either fail-count > 0 [as-red ajoin ["failed: " fail-count]][ajoin ["failed: " fail-count]]
		as-purple ajoin ["skipped: " skip-count]
	]
	if fail-count > 0 [
		print as-red ajoin ["^/Failed tests:^/  " mold/flat failed]
	]
	print ""
	quit/return either fail-count > 0 [1][0]
]

;;=============================================================================
;; Options and fixtures
;;=============================================================================

args: system/options/args
quick?: did find args "--quick"

dt: 1.0 / 60

near?: func ["Compares numbers or pairs with a tolerance" a b /within eps][
	eps: any [eps 0.01]
	either pair? a [
		all [eps >= abs a/x - b/x  eps >= abs a/y - b/y]
	][	eps >= abs a - b ]
]
run: func ["Advances the world" world [handle!] steps [integer!]][
	loop steps [b2/step world dt]
	world
]
ground: func ["Adds a static ground with its top at 0" world [handle!] /local body][
	body: b2/body world [position: 0x-1]
	b2/box body 100x2
	body
]
dynamic: func ["Adds a dynamic body with a 1x1 box" world [handle!] pos [pair!] /local body][
	body: b2/body world [type: 'dynamic position: pos]
	b2/box body 1x1
	body
]
invalid-arg?: func ["True when the code raises invalid-arg with the argument" code [block!] arg /local e][
	e: try code
	any [
		all [error? e  e/id = 'invalid-arg  arg = e/arg1  true]
		e
	]
]

;;=============================================================================
group "Module surface"
;;=============================================================================

--test-- "module imported"   [module? b2]
--test-- "native version"    [3.2.0 = b2/version]
--test-- "the generated _init command is hidden" [none? in b2 '_init]

;;=============================================================================
group "World"
;;=============================================================================

--test-- "world without options"   [handle? w: b2/world none]
--test-- "default gravity"         [0x-10 = w/gravity]
--test-- "world with options"      [w: b2/world [gravity: 0x9.5 sleeping: false]  all [0x9.5 = w/gravity  not w/sleeping]]
--test-- "options are resolved"    [g: 1x2  w: b2/world [gravity: g]  1x2 = w/gravity]
--test-- "gravity can be changed"  [w/gravity: 0x-5  0x-5 = w/gravity]
--test-- "max-speed can be changed"[w/max-speed: 100  100.0 = w/max-speed]
--test-- "thresholds can be changed" [
	w/hit-threshold: 2  w/bounce-threshold: 0.5
	all [2.0 = w/hit-threshold  0.5 = w/bounce-threshold]
]
--test-- "continuous can be changed" [w/continuous: false  not w/continuous]
--test-- "user data of any type"   [w/data: [a b]  [a b] = w/data]
--test-- "an empty world has no bounds" [none? w/bounds]
--test-- "world can be molded"     [string? mold w]
--test-- "query lists the fields"  [did find query w none 'gravity]
--test-- "query of fields"         [[gravity: 0x-5 workers: 1] = query w [gravity workers]]

--rejects-- "an unknown world option"          [b2/world [nonsense: 1]]
--rejects-- "an option of a wrong type"        [b2/world [gravity: 10]]
--rejects-- "an option without a value"        [b2/world [gravity]]
--rejects-- "a value without an option"        [b2/world [10]]
--rejects-- "a field of other handle"          [b2/world [friction: 1.0]]
--rejects-- "a read-only field as an option"   [b2/world [bodies: []]]
--rejects-- "too many workers"                 [b2/world [workers: 1000]]
--rejects-- "zero max-speed"                   [w/max-speed: 0]
--rejects-- "getting an unknown field"         [w/nonsense]
--rejects-- "setting an unknown field"         [w/nonsense: 1]
--rejects-- "a number out of the float range"  [w/max-speed: 1e300]
--test-- "an invalid option is reported by its name" [
	invalid-arg? [b2/world [gravity: 0x1 nonsense: 1]] to set-word! 'nonsense
]
--test-- "an error in options is passed" [error? try [b2/world [gravity: this-word-has-no-value]]]

;;=============================================================================
group "Bodies"
;;=============================================================================

w: b2/world none
--test-- "body without options is static" [b: b2/body w none  all ['static = b/type  0x0 = b/position]]
--test-- "body with options" [
	b: b2/body w [
		type: 'dynamic  position: 1x2  angle: 0.5
		linear-velocity: 3x4  angular-velocity: 1.5
		linear-damping: 0.5  angular-damping: 0.25  gravity-scale: 2
		sleeping: false  bullet: true  fixed-rotation: false  data: "x"
	]
	all [
		'dynamic = b/type  1x2 = b/position  near? b/angle 0.5
		3x4 = b/linear-velocity  1.5 = b/angular-velocity
		0.5 = b/linear-damping  0.25 = b/angular-damping  2.0 = b/gravity-scale
		not b/sleeping  b/bullet  not b/fixed-rotation  "x" = b/data
	]
]
--test-- "every type of a body" [
	foreach t [static kinematic dynamic][b/type: t  if t <> b/type [fail ajoin ["not " t]]]
	true
]
--test-- "position can be changed"      [b/position: 5x6  all [5x6 = b/position  near? b/angle 0.5]]
--test-- "angle can be changed"         [b/angle: pi / 2  all [5x6 = b/position  near? b/angle pi / 2]]
--test-- "body can be disabled"         [b/enabled: false  not b/enabled]
--test-- "body can be enabled"          [b/enabled: true  b/enabled]
--test-- "rotation can be fixed"        [b/fixed-rotation: true  b/fixed-rotation]
--test-- "body without shapes has no bounds and mass" [all [none? b/bounds  0.0 = b/mass]]
--test-- "body knows its world"         [w = b/world]
--test-- "world knows its bodies"       [all [2 = length? w/bodies  b = last w/bodies]]
--test-- "local and world points" [
	b/position: 1x1
	all [near? 1x2 b2/world-point b 1x0  near? 1x0 b2/local-point b 1x2]
]
--rejects-- "a body in a body"            [b2/body b none]
--rejects-- "an unknown body type"        [b2/body w [type: 'nonsense]]
--rejects-- "a shape type as a body type" [b2/body w [type: 'circle]]
--rejects-- "negative damping"            [b2/body w [linear-damping: -1]]
--rejects-- "setting of a read-only field" [b/mass: 10]
--test-- "a refused body does not stay in the world" [2 = length? w/bodies]

;;=============================================================================
group "Shapes"
;;=============================================================================

b: b2/body w [type: 'dynamic]
--test-- "box" [
	s: b2/box b 2x4
	all [
		'polygon = s/type  0.0 = s/radius  8.0 = b/mass  b = s/body
		[-1x-2 1x-2 1x2 -1x2] = s/points
	]
]
--test-- "body knows its shapes"  [all [1 = length? b/shapes  s = first b/shapes]]
--test-- "box at a position"      [s: b2/box/at b 1x1 3x0  3x0 = s/center]
--test-- "rotated box"            [s: b2/box/rotate b 2x4 pi / 2  near? 2x-1 first s/points]
--test-- "rounded box"            [s: b2/box/round b 1x1 0.25  0.25 = s/radius]
--test-- "circle"                 [s: b2/circle b 0.5  all ['circle = s/type  0.5 = s/radius  0x0 = s/center  none? s/points]]
--test-- "circle at a position"   [s: b2/circle/at b 1 2x3  2x3 = s/center]
--test-- "capsule"                [s: b2/capsule b 0x-1 0x1 0.5  all ['capsule = s/type  [0x-1 0x1] = s/points  0.5 = s/radius]]
--test-- "segment"                [s: b2/segment b 0x0 5x0  all ['segment = s/type  [0x0 5x0] = s/points]]
--test-- "polygon from pairs"     [s: b2/polygon b [0x0 2x0 1x2]  all ['polygon = s/type  3 = length? s/points]]
--test-- "polygon from a float32! vector" [s: b2/polygon b #(float32! [0 0 2 0 1 2])  3 = length? s/points]
--test-- "polygon from a float64! vector" [s: b2/polygon b #(float64! [0 0 2 0 1 2])  3 = length? s/points]
--test-- "polygon is a convex hull"       [s: b2/polygon b [0x0 4x0 2x1 4x4 0x4]  4 = length? s/points]
--test-- "rounded polygon"        [s: b2/polygon/round b [0x0 2x0 1x2] 0.1  near? 0.1 s/radius]
--test-- "shape with options" [
	s: b2/box/with b 1x1 [
		density: 3  friction: 0.25  restitution: 0.5  rolling: 0.125  tangent-speed: 2
		color: 10.20.30  category: 2  mask: 5  group: -1
		contact-events: true  hit-events: true  sensor-events: true  data: 'x
	]
	all [
		3.0 = s/density  0.25 = s/friction  0.5 = s/restitution  0.125 = s/rolling  2.0 = s/tangent-speed
		10.20.30 = s/color  2 = s/category  5 = s/mask  -1 = s/group
		s/contact-events  s/hit-events  s/sensor-events  'x = s/data  not s/sensor
	]
]
--test-- "fields can be changed" [
	s/friction: 1  s/restitution: 0  s/mask: -1  s/group: 0  s/color: none  s/hit-events: false  s/tangent-speed: -1
	all [1.0 = s/friction  0.0 = s/restitution  -1 = s/mask  0 = s/group  none? s/color  not s/hit-events  -1.0 = s/tangent-speed]
]
--test-- "black is a color too"   [s/color: 0.0.0  0.0.0 = s/color]
--test-- "density changes the mass" [
	b: b2/body w [type: 'dynamic]  s: b2/box b 1x1
	s/density: 5
	5.0 = b/mass
]
--test-- "sensor"                 [s: b2/circle/with b 1 [sensor: true]  s/sensor]
--test-- "bounds of a shape"      [s: b2/box b 2x2  near?/within first s/bounds -1x-1 0.2]

b: b2/body w none
--test-- "chain" [
	c: b2/chain/with b [10x0 0x0 -10x0] [friction: 0.25 category: 4]
	all [handle? c  [10x0 0x0 -10x0] = c/points  0.25 = c/friction  4 = c/category  b = c/body]
]
--test-- "looped chain" [c: b2/chain/loop b [0x0 4x0 4x4 0x4]  [0x0 4x0 4x4 0x4 0x0] = c/points]
--test-- "chain can be changed"   [c/restitution: 0.5  c/color: 1.2.3  all [0.5 = c/restitution  1.2.3 = c/color]]
--test-- "body reports chains as shapes" [all [2 = length? b/shapes  c = second b/shapes]]

--rejects-- "a shape in a world"               [b2/box w 1x1]
--rejects-- "a box of no size"                 [b2/box b 0x1]
--rejects-- "a box of a negative size"         [b2/box b -1x1]
--rejects-- "a circle of no size"              [b2/circle b 0]
--rejects-- "a capsule with the same centers"  [b2/capsule b 1x1 1x1 1]
--rejects-- "a segment of no length"           [b2/segment b 1x1 1x1]
--rejects-- "a polygon of two points"          [b2/polygon b [0x0 1x1]]
--rejects-- "a polygon of too many points"     [b2/polygon b [0x0 1x0 2x1 3x2 3x3 2x4 1x4 0x3 -1x2]]
--rejects-- "a polygon with points in a line"  [b2/polygon b [0x0 1x0 2x0]]
--rejects-- "a polygon with other values"      [b2/polygon b [0x0 1x0 a]]
--rejects-- "a polygon from no points"         [b2/polygon b []]
--rejects-- "a polygon from odd values"        [b2/polygon b #(float32! [0 0 2 0 1])]
--rejects-- "a polygon from integer values"    [b2/polygon b #(int32! [0 0 2 0 1 2])]
--rejects-- "a chain of one point"             [b2/chain b [0x0]]
--rejects-- "a loop of two points"             [b2/chain/loop b [0x0 1x0]]
--rejects-- "a chain with the same points"     [b2/chain b [0x0 1x0 1x0 2x0]]
--rejects-- "negative friction"                [b2/box/with b 1x1 [friction: -1]]
--rejects-- "changing of a sensor"             [s/sensor: true]
--test-- "refused shapes do not stay in the body" [2 = length? b/shapes]

;;=============================================================================
group "Simulation"
;;=============================================================================

w: b2/world none
g: ground w
b: dynamic w 0x5
--test-- "step returns the world"      [w = b2/step w dt]
--test-- "body falls"                  [run w 30  all [b/position/y < 5  b/linear-velocity/y < 0]]
--test-- "body lands on the ground"    [run w 120  near? b/position/y 0.5]
--test-- "step takes a time! value"    [b2/step w 0:0:0.0166  true]
--test-- "step with a count of substeps" [b2/step/substeps w dt 8  true]
--test-- "step reports its time"       [all [time? w/step-time  w/step-time > 0:0:0]]
--test-- "contact is counted"          [1 = w/contact-count]
--test-- "touching shapes of a body"   [(reduce [first g/shapes]) = b/touching]
--test-- "touching shapes of a shape"  [x: first g/shapes  b/shapes = x/touching]
--test-- "body falls asleep"           [run w 120  all [not b/awake  0 = w/awake-count]]
--test-- "body can be awaken"          [b/awake: true  all [b/awake  1 = w/awake-count]]
--test-- "moving of a sleeping body wakes it" [run w 120  all [not b/awake  b/position: b/position + 0x1  b/awake  run w 60  near? b/position/y 0.5]]
--test-- "zero time does not move anything" [p: b/position  b2/step w 0  p = b/position]
--rejects-- "a negative time"          [b2/step w -1]
--rejects-- "no substeps"              [b2/step/substeps w dt 0]
--test-- "simulation is deterministic" [
	positions: copy []
	loop 2 [
		w: b2/world none  ground w
		repeat i 10 [dynamic w as-pair (i % 3 * 0.4) i * 1.5]
		run w 200
		append/only positions collect [foreach x w/bodies [keep x/position]]
	]
	positions/1 == positions/2
]
--test-- "more workers give the same result" [
	w: b2/world [workers: 4]  ground w
	repeat i 10 [dynamic w as-pair (i % 3 * 0.4) i * 1.5]
	run w 200
	all [4 = w/workers  positions/1 == collect [foreach x w/bodies [keep x/position]]]
]
--test-- "a body lands on a chain from its solid side" [
	w: b2/world none
	b2/chain b2/body w none [10x0 0x0 -10x0]
	b: dynamic w 0x3
	run w 200
	near? b/position/y 0.5
]
--test-- "a body falls through a chain from the other side" [
	w: b2/world none
	b2/chain b2/body w none [-10x0 0x0 10x0]
	b: dynamic w 0x3
	run w 200
	b/position/y < -10
]
--test-- "filtered shapes do not collide" [
	w: b2/world none  g: ground w
	b: b2/body w [type: 'dynamic position: 0x3]
	b2/box/with b 1x1 [mask: 2]
	run w 120
	b/position/y < -2
]

;;=============================================================================
group "Forces"
;;=============================================================================

w: b2/world [gravity: 0x0]
b: dynamic w 0x0
--test-- "impulse changes the velocity"  [b2/apply-impulse b 2x0  near? 2x0 b/linear-velocity]
--test-- "impulse out of the center"     [b2/apply-impulse/at b 0x1 0.5x0  b/angular-velocity > 0]
--test-- "spin"                          [b: dynamic w 10x0  b2/apply-spin b 1  near? b/angular-velocity 1 / b/inertia]
--test-- "force"                         [b: dynamic w 20x0  b2/apply-force b 0x60  b2/step w dt  near? 0x1 b/linear-velocity]
--test-- "force out of the center"       [b2/apply-force/at b 0x60 (b/position + 0.5x0)  b2/step w dt  b/angular-velocity > 0]
--test-- "torque"                        [b: dynamic w 30x0  b2/apply-torque b 10  b2/step w dt  near? b/angular-velocity (10 * dt / b/inertia)]
--test-- "commands return the body"      [b = b2/apply-torque b 0]
--test-- "explosion pushes away"         [
	b: dynamic w 42x0
	b2/explode w 40x0 5 10
	b2/step w dt
	b/linear-velocity/x > 0
]
--test-- "explosion with a mask" [
	b: dynamic w 52x0
	b2/explode/mask w 50x0 5 10 2
	b2/step w dt
	0x0 = b/linear-velocity
]
--rejects-- "a force on a world"  [b2/apply-force w 1x1]

;;=============================================================================
group "Joints"
;;=============================================================================

new-world: does [w: b2/world none  a: b2/body w [position: 0x10]]
new-world
new-joint: func [type opts /local b][
	b: b2/body w [type: 'dynamic position: 2x10]
	b2/circle b 0.5
	b2/joint type a b opts
]
--test-- "revolute joint" [
	new-world
	j: new-joint 'revolute [anchor: 0x10]
	run w 60
	all [
		'revolute = j/type  a = j/body-a  w = j/world
		near? 0x10 j/anchor-a  near? 0x10 j/anchor-b
		near? 2 square-root (j/body-b/position/x ** 2) + ((j/body-b/position/y - 10) ** 2)
		j/value <> 0
	]
]
--test-- "revolute limits" [
	new-world
	j: new-joint 'revolute [anchor: 0x10 limit: true lower: -0.5 upper: 0.5]
	run w 200
	near?/within j/value -0.5 0.05
]
--test-- "motor of a revolute joint" [
	new-world
	j: new-joint 'revolute [motor: true motor-speed: 3 max-motor: 10000]
	run w 60
	all [j/motor  3.0 = j/motor-speed  near? j/speed 3]
]
--test-- "spring of a revolute joint" [
	new-world
	j: new-joint 'revolute [spring: true hertz: 5 damping: 1 target: 1]
	run w 200
	near? j/value 1
]
--test-- "distance joint has the initial length" [
	new-world
	j: new-joint 'distance none
	all [2.0 = j/length  near? 2 j/value  run w 60  near? 2 j/value]
]
--test-- "prismatic joint moves along its axis" [
	new-world
	j: new-joint 'prismatic [axis: 0x1 limit: true lower: -3 upper: 0]
	run w 200
	near?/within j/body-b/position 2x7 0.05
]
--test-- "weld joint" [
	new-world
	j: new-joint 'weld none
	run w 60
	near?/within j/body-b/position 2x10 0.05
]
--test-- "wheel joint"  [j: new-joint 'wheel [axis: 0x1 spring: true hertz: 4 damping: 0.7]  all [j/spring  4.0 = j/hertz]]
--test-- "filter joint" [j: new-joint 'filter none  'filter = j/type]
--test-- "motor joint pulls the body to the anchor" [
	new-world
	j: new-joint 'motor [linear-hertz: 5 linear-damping: 1 spring-force: 1000]
	j/anchor-a: -4x12
	run w 200
	near?/within j/body-b/position -4x12 0.1
]
--test-- "fields of other types are none"  [all [none? j/length  none? j/motor  none? j/value]]
--test-- "limits do not depend on the order" [
	new-world
	j: new-joint 'prismatic [upper: 5 lower: 3]  k: new-joint 'prismatic [lower: 3 upper: 5]
	all [3.0 = j/lower  5.0 = j/upper  3.0 = k/lower  5.0 = k/upper]
]
--test-- "body knows its joints"  [(reduce [k]) = k/body-b/joints]
--test-- "world knows its joints" [all [did find w/joints j  did find w/joints k]]
--test-- "force which holds the joint" [
	new-world
	j: new-joint 'distance [anchor-a: 2x14]
	run w 200
	near?/within j/force/y 7.85 0.2
]
--test-- "joint event above the threshold" [
	j/force-threshold: 1
	b2/step w dt
	(reduce [j]) = b2/events w 'joint
]
--rejects-- "an unknown joint type"            [new-joint 'nonsense none]
--rejects-- "a joint with a single body"       [b2/joint 'weld a a none]
--rejects-- "a joint between worlds"           [b2/joint 'weld a b2/body b2/world none none none]
--rejects-- "a zero axis"                      [new-joint 'wheel [axis: 0x0]]
--rejects-- "an option of another joint type"  [new-joint 'weld [motor: true]]
--rejects-- "setting a field of another type"  [j/target: 1]

;;=============================================================================
group "Events"
;;=============================================================================

w: b2/world none
g: ground w
b: b2/body w [type: 'dynamic position: 0x5]
s: b2/box/with b 1x1 [contact-events: true hit-events: true]
collect-events: func [type steps /local out][
	out: copy []
	loop steps [b2/step w dt  append out b2/events w type]
	out
]
--test-- "no events at the start"  [[] = b2/events w 'begin]
--test-- "move events" [
	b2/step w dt
	e: b2/events w 'move
	all [4 = length? e  b = e/1  e/2 = b/position  e/3 = b/angle  e/4 = false]
]
--test-- "begin event"  [
	e: collect-events 'begin 100
	all [did find e s  did find e first g/shapes  2 = length? e]
]
b/position: 0x5
--test-- "end event"    [e: collect-events 'end 10  all [2 = length? e  did find e s]]
--test-- "hit event" [
	e: collect-events 'hit 100
	all [5 <= length? e  did find copy/part e 2 s  pair? e/3  1 = abs e/4/y  e/5 > 5]
]
--test-- "a block can be reused" [
	out: [1 2 3]
	b2/step w dt
	all [same? out b2/events/into w 'begin out  empty? out]
]
--test-- "a sensor detects a body" [
	z: b2/box/with b2/body w [position: 0x3] 4x1 [sensor: true sensor-events: true]
	s/sensor-events: true
	b/position: 0x8  b/linear-velocity: 0x0
	e: collect-events 'sensor-begin 60
	(reduce [z s]) = e
]
--test-- "overlaps of a sensor" [
	b/position: 0x3  b/linear-velocity: 0x0
	loop 2 [b2/step w dt]
	(reduce [s]) = z/touching
]
--test-- "a sensor detects the end" [b/position: 0x20  (reduce [z s]) = collect-events 'sensor-end 5]
--test-- "a chain is reported instead of its segment" [
	w: b2/world none
	c: b2/chain b2/body w none [10x0 0x0 -10x0]
	b: b2/body w [type: 'dynamic position: 5x1]
	s: b2/box/with b 1x1 [contact-events: true]
	e: collect-events 'begin 60
	all [did find e c  did find e s  (reduce [c]) = b/touching]
]
--test-- "a released shape in an event is none" [
	b/position: 5x5
	b2/step w dt
	release b
	e: b2/events w 'end
	all [2 = length? e  did find e none  did find e c]
]
--rejects-- "an unknown event type"   [b2/events w 'nonsense]
--rejects-- "a protected output"      [b2/events/into w 'move protect copy []]

;;=============================================================================
group "Queries"
;;=============================================================================

w: b2/world none
s1: b2/box/at b2/body w none 1x4 5x0
s2: b2/circle/at/with b2/body w none 1 10x0 [category: 2]
--test-- "ray hits the closest shape" [
	e: b2/cast-ray w 0x0 20x0
	all [4 = length? e  s1 = e/1  near? 4.5x0 e/2  near? -1x0 e/3  near? 0.225 e/4]
]
--test-- "ray hits all shapes in order" [
	e: b2/cast-ray/all w 0x0 20x0
	all [8 = length? e  s1 = e/1  s2 = e/5  near? 9x0 e/6]
]
--test-- "ray in the other direction"   [s2 = first b2/cast-ray w 20x0 0x0]
--test-- "ray with a mask"              [s2 = first b2/cast-ray/mask w 0x0 20x0 2]
--test-- "ray which hits nothing"       [all [none? b2/cast-ray w 0x10 20x10  [] = b2/cast-ray/all w 0x10 20x10]]
--test-- "overlap"                      [(reduce [s1]) = b2/overlap w 4x-1 6x1]
--test-- "overlap with swapped corners" [(reduce [s1]) = b2/overlap w 6x1 4x-1]
--test-- "overlap of more shapes"       [2 = length? b2/overlap w 0x-5 20x5]
--test-- "overlap with a mask"          [(reduce [s2]) = b2/overlap/mask w 0x-5 20x5 2]
--test-- "shapes at a point"            [(reduce [s2]) = b2/shapes-at w 10.5x0.5]
--test-- "shapes at a point in the bounds, but not inside" [[] = b2/shapes-at w 10.9x0.9]

;;=============================================================================
group "Drawing"
;;=============================================================================

w: b2/world none
b: b2/body w none
--test-- "an empty world" [[] = b2/draw w]
b2/box/with b 2x2 [color: 1.2.3]
--test-- "a box" [[fill 1.2.3.128 pen 1.2.3.255 polygon -1x-1 1x-1 1x1 -1x1] = b2/draw w]
--test-- "a color is not repeated" [
	b2/circle/at/with b 1 5x0 [color: 1.2.3]
	did parse b2/draw w [
		'fill tuple! 'pen tuple! some ['polygon 4 pair! | 'circle pair! decimal! 'line 2 pair!]
	]
]
--test-- "all kinds of shapes" [
	b2/capsule b 0x5 5x5 1
	b2/box/round b 1x1 0.5
	b2/segment b 0x0 9x9
	b2/chain b [9x0 0x0 -9x0]
	did parse b2/draw w [some [
		['fill | 'pen] tuple!
		| 'polygon 4 100 pair!
		| 'circle pair! decimal!
		| 'line 2 pair!
		| 'point pair!
	]]
]
--test-- "a rounded shape fits its bounds" [
	w: b2/world none  b: b2/body w none
	b2/capsule b 0x0 4x0 1
	d: find/tail b2/draw w 'polygon
	x1: x2: y1: y2: 0
	foreach p d [x1: min x1 p/x  x2: max x2 p/x  y1: min y1 p/y  y2: max y2 p/y]
	all [near? x1 -1  near? x2 5  near? y1 -1  near? y2 1]
]
--test-- "only selected parts" [
	d: b2/draw/show w [bounds]
	all [none? find d 'polygon  did parse d ['pen tuple! 'line 5 pair!]]
]
--test-- "a block can be reused" [out: copy [1 2 3]  all [same? out b2/draw/into w out  'fill = first out]]
--test-- "words of the result are bound and without a value" [
	d: b2/draw w
	all [w <> context? d/1  not value? d/1]
]
--test-- "internal words are hidden" [all [none? in b2 'init-draw  none? in b2 'draw-words]]
--rejects-- "an unknown part"     [b2/draw/show w [nonsense]]

;;=============================================================================
group "Lifetime of handles"
;;=============================================================================

--test-- "bodies live without a reference" [
	w: b2/world none  ground w  dynamic w 0x1
	recycle recycle
	run w 10
	all [2 = length? w/bodies  handle? first w/bodies/2/shapes]
]
--test-- "a body keeps its world" [
	b: dynamic b2/world none 0x5
	recycle recycle
	run b/world 10
	b/position/y < 5
]
--test-- "a cycle in the user data does not break the recycling" [
	b/data: b  w/data: object [world: w  bodies: w/bodies]
	recycle recycle
	b = b/data
]
--test-- "user data survive the recycling" [
	b/data: append copy "ab" "c"
	recycle recycle
	"abc" = b/data
]
--test-- "releasing of a body removes it from the world" [
	w: b2/world none  ground w  b: dynamic w 0x5  s: first b/shapes
	release b
	all [1 = length? w/bodies  none? s/friction  none? b/position]
]
--rejects-- "using of a released body"           [b2/box b 1x1]
--rejects-- "setting of a dead shape"            [s/friction: 1]
--test-- "releasing of a shape" [
	b: dynamic w 0x5
	release first b/shapes
	all [[] = b/shapes  0.0 = b/mass]
]
--test-- "releasing of a body destroys its joints" [
	a: dynamic w 0x5  b: dynamic w 2x5
	j: b2/joint 'weld a b none
	release b
	all [none? j/type  [] = a/joints  [] = w/joints]
]
--test-- "releasing of a joint" [
	b: dynamic w 2x5
	j: b2/joint 'weld a b none
	release j
	all [[] = a/joints  [] = w/joints]
]
--test-- "releasing of a chain" [
	b: b2/body w none
	release b2/chain b [9x0 0x0 -9x0]
	[] = b/shapes
]
--test-- "releasing of a world" [
	release w
	all [none? w/gravity  none? a/position]
]
--rejects-- "using of a released world"          [b2/step w dt]
--test-- "a handle of a destroyed world does not name an object of a new one" [
	w: b2/world none  b: b2/body w [position: 1x1]
	release w
	w: b2/world none  b2/body w [position: 2x2]
	none? b/position
]
--rejects-- "a handle of another extension"      [b2/step binary #{} dt]

;;=============================================================================
group "Stress"
;;=============================================================================

either quick? [
	--skip-- "many bodies made and released (--quick)"
	--skip-- "more worlds than Box2D allows at once (--quick)"
][
	--test-- "many bodies made and released" [
		w: b2/world none  ground w
		n: 0
		loop 3000 [
			b: dynamic w as-pair n % 20 5
			n: n + 1
			if n % 3 <> 0 [release b]
			if n % 100 = 0 [b2/step w dt  recycle]
		]
		all [1001 = length? w/bodies  handle? run w 10]
	]
	--test-- "more worlds than Box2D allows at once" [
		loop 500 [w: b2/world none  dynamic w 0x0  b2/step w dt  w: none  recycle]
		true
	]
]

summary
