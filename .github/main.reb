Rebol [
	purpose: "Specification for the Rebol-Box2D CI workflow"
]

name: "Rebol-Box2D CI"
nest: %Rebol-Box2D.nest
on: [
	push pull_request [branches: [main]]
]
jobs: [
	windows [runs-on: windows-2022 arch: [x64 x86 arm64]]
	linux   [arch: [x64 x86]]
	macos   [arch: [x64 arm64] if-rule: manual]
]
steps: [
	install "32bit gcc" [gcc-multilib] only linux
	cache  @box2d
	lib    "Static Box2D library @ARCH@" %cmake-box2d-@ARCH@
	build  "Rebol/Box2D extension @ARCH@" %box2d-@ARCH@.rebx %box2d-@OS@-@ARCH@.rebx
	test   %ci-test.r3 skip [windows-x86 windows-arm64 linux-x86]
	upload %*.rebx@GZ@
]
