//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Box2D extension
// SPDX-License-Identifier: MIT
// =============================================================================
// Setup of the Box2D extension.
//
// Box2d_Init() is called from the generated `_init` command when the module
// body evaluates. The entry points themselves (RX_Init, RX_Quit, RX_Abi and
// RX_Call of the library build, OS_Init_Ext_Box2d of the embedded one) are
// generated into gen-box2d.c.
//

#include "gen-box2d.h"

// Symbols of the registered handle types. Declared in the generated header
// (from the spec's `c-header:`), defined here.
REBCNT Handle_B2World = 0;
REBCNT Handle_B2Body  = 0;
REBCNT Handle_B2Shape = 0;
REBCNT Handle_B2Chain = 0;
REBCNT Handle_B2Joint = 0;

static REBCNT Register(const char *name, const char *fields, REB_HANDLE_EVAL_PATH get, REB_HANDLE_EVAL_PATH set) {
	REBHSP spec = {0};
	spec.size     = sizeof(B2Ref);
	spec.flags    = HANDLE_REQUIRES_HOB_ON_FREE;
	spec.free     = B2Ref_free;
	spec.get_path = get;
	spec.set_path = set;
	spec.mold     = B2Ref_mold;
	spec.fields   = fields;
	return RL_REGISTER_HANDLE_SPEC(cb_cast(name), &spec, sizeof(spec));
}

// Returns plain TRUE/FALSE, NOT an RXR_* code: RXR_FALSE is 3, which is
// truthy in C. The generated handler raises an error on FALSE, so the
// import fails.
int Box2d_Init(void) {
	Handle_B2World = Register("b2-world", BOX2D_B2_WORLD_FIELDS, B2World_get_path, B2World_set_path);
	Handle_B2Body  = Register("b2-body",  BOX2D_B2_BODY_FIELDS,  B2Body_get_path,  B2Body_set_path);
	Handle_B2Shape = Register("b2-shape", BOX2D_B2_SHAPE_FIELDS, B2Shape_get_path, B2Shape_set_path);
	Handle_B2Chain = Register("b2-chain", BOX2D_B2_CHAIN_FIELDS, B2Chain_get_path, B2Chain_set_path);
	Handle_B2Joint = Register("b2-joint", BOX2D_B2_JOINT_FIELDS, B2Joint_get_path, B2Joint_set_path);

	return IS_HANDLE_REGISTERED(Handle_B2World)
	    && IS_HANDLE_REGISTERED(Handle_B2Body)
	    && IS_HANDLE_REGISTERED(Handle_B2Shape)
	    && IS_HANDLE_REGISTERED(Handle_B2Chain)
	    && IS_HANDLE_REGISTERED(Handle_B2Joint);
}
