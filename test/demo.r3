Rebol [
	Title:   "Rebol/Box2D demo"
	Needs:   3.22.23
	Purpose: {
		Simulates a small scene and draws it using the Blend2D extension.

		Usage:
			r3 demo.r3        ;; saves an image of each half a second
	}
]

if modules-dir: get-env 'REBOL_MODULES_DIR [
	system/options/modules: dirize to-rebol-file modules-dir
]

b2:  import box2d
b2d: import blend2d

world: b2/world none

;- ground: a smooth chain, made from the right to the left, so its solid side is up
hills: copy []
x: 30
while [x >= -30][
	append hills as-pair x either x > 6 [(cos (to decimal! x - 6)) - 1.0][0]
	x: x - 0.5
]
ground: b2/body world none
b2/chain ground hills

;- pyramid of boxes
repeat row 8 [
	repeat col 9 - row [
		position: as-pair -18 + (row * 0.55) + (col * 1.1) row - 0.5
		box: b2/body world [type: 'dynamic position: position]
		b2/box box 1x1
	]
]

;- bridge: planks connected by hinges
prev: ground
repeat i 10 [
	plank: b2/body world compose [type: 'dynamic position: (as-pair i - 5.5 10)]
	b2/box/round plank 0.8x0.1 0.05
	b2/joint 'revolute prev plank compose [anchor: (as-pair i - 6 10)]
	prev: plank
]
b2/joint 'revolute prev ground [anchor: 5x10]
repeat i 3 [
	b2/circle b2/body world compose [type: 'dynamic position: (as-pair i * 2 - 4 13)] 0.5
]

;- car: wheels are on springs and the rear one has a motor
car: b2/body world [type: 'dynamic position: 8x3]
b2/polygon car [-1.5x-0.4 1.5x-0.4 1.5x0 0.2x0.7 -1x0.7 -1.5x0.2]
foreach [offset motor?] reduce [-1 true 1 false][
	position: car/position + as-pair offset -0.6
	wheel: b2/body world [type: 'dynamic position: position]
	b2/circle/with wheel 0.4 [friction: 1.5]
	b2/joint 'wheel car wheel [
		axis: 0x1  spring: true  hertz: 5  damping: 0.7
		motor: motor?  motor-speed: -20  max-motor: 5
	]
]

;- wrecking ball
ball: b2/body world [type: 'dynamic position: -22x11]
b2/circle/with ball 1 [density: 8]
b2/joint 'distance b2/body world [position: -14x11] ball none

;- drawing: 20 pixels per meter, y goes up
size:  960x480
paint: [
	fill 30.34.42 fill-all
	line-width 0.05 point-size 0.1
	translate 520x400 scale 20x-20 :commands
]
commands: copy []
repeat frame 360 [
	b2/step world 1.0 / 60
	if frame % 30 = 0 [
		b2/draw/into world commands
		save ajoin [%frame- next form 1000 + frame %.png] b2d/draw size paint
	]
]
print ["Bodies:" length? world/bodies "awake:" world/awake-count "last step:" world/step-time]
