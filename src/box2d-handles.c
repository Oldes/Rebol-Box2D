//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Box2D extension
// SPDX-License-Identifier: MIT
// =============================================================================
// Handles of the Box2D extension and their path accessors.
//
// Lifetime
// --------
// An object lives as long as its owner: the world owns bodies and joints, a
// body owns its shapes and chains. The owner's handle holds handles of all its
// children, so an object may be used without keeping its handle in a variable
// and Box2D's user data may point to the handle's context - every event or
// query then returns the same handle the object was made with. A child holds
// its owner too, so having any handle keeps the whole world.
//
// `release` of any handle destroys its object at once. Objects destroyed by
// Box2D together with another one (shapes and joints of a body) are found out
// from their id, which is not valid anymore: fields of such a handle are none.
// Dead handles are removed from the owner when enough of them could be there.
//

#include "gen-box2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>

#define REF(hob) ((B2Ref*)HOB_DATA(hob))

// Color of a shape is none when its customColor is 0, so black is stored with
// this bit set, which is not used by Box2D.
#define B2_COLOR_SET 0x01000000


//== references ===============================================================

// Makes a handle without an object - its id is set by the caller. When it stays
// unset, the handle is dead and the owner drops it later.
//
// The block with references is wrapped in another one, because GC enters a
// handle's series each time it meets the handle, even when it was marked
// already. Blocks inside of it are entered only once, so without the wrapper a
// cycle (like a body referred from its own data) would never end.
REBHOB* B2Ref_make(REBCNT type, REBHOB *owner) {
	RXIARG  arg = {0};
	B2Ref  *ref;
	REBHOB *hob = RL_MAKE_HANDLE_CONTEXT(type);

	if (!hob) return NULL;
	ref = REF(hob);
	ref->purge = 32;
	ref->refs  = RL_MAKE_BLOCK(B2_REFS_FIRST);
	hob->series = RL_MAKE_BLOCK(1);
	arg.series = ref->refs;
	RL_SET_VALUE(hob->series, 0, arg, RXT_BLOCK);

	CLEARS(&arg);
	RL_SET_VALUE(ref->refs, B2_REFS_DATA, arg, RXT_NONE);
	if (!owner) {
		RL_SET_VALUE(ref->refs, B2_REFS_OWNER, arg, RXT_NONE);
		return hob;
	}
	B2Ref_append(ref->refs, owner);

	ref->world = REF(owner)->world;

	ref = REF(owner);
	if (SERIES_TAIL(ref->refs) >= ref->purge) {
		// Remove the dead children. Its cost is spread over all the calls
		// which were needed to get here.
		REBCNT from, to = B2_REFS_FIRST;
		for (from = B2_REFS_FIRST; from < SERIES_TAIL(ref->refs); from++) {
			RL_GET_VALUE(ref->refs, from, &arg);
			if (!B2Ref_is_live(arg.handle.hob)) continue;
			if (from != to) RL_SET_VALUE(ref->refs, to, arg, RXT_HANDLE);
			to++;
		}
		SERIES_TAIL(ref->refs) = to;
		BLK_TERM(ref->refs);
		ref->purge = MAX(32, 2 * to);
	}
	B2Ref_append(ref->refs, hob);
	return hob;
}

// TRUE when the handle was not released and its object still exists.
REBOOL B2Ref_is_live(REBHOB *hob) {
	B2Ref *ref;
	if (!hob || !IS_USED_HOB(hob)) return FALSE;
	ref = REF(hob);
	if (!b2World_IsValid(ref->world)) return FALSE;
	if (hob->sym == Handle_B2World) return TRUE;
	if (hob->sym == Handle_B2Body)  return b2Body_IsValid(ref->body);
	if (hob->sym == Handle_B2Shape) return b2Shape_IsValid(ref->shape);
	if (hob->sym == Handle_B2Chain) return b2Chain_IsValid(ref->chain);
	if (hob->sym == Handle_B2Joint) return b2Joint_IsValid(ref->joint);
	return FALSE;
}

// Handle of a shape reported by Box2D, NULL when it does not exist anymore.
// Segments of a chain have its handle as their user data.
REBHOB* B2Ref_of_shape(b2ShapeId id) {
	return b2Shape_IsValid(id) ? (REBHOB*)b2Shape_GetUserData(id) : NULL;
}

void B2Ref_to_arg(REBHOB *hob, RXIARG *arg) {
	CLEARS(arg);
	arg->handle.hob   = hob;
	arg->handle.type  = hob->sym;
	arg->handle.flags = hob->flags;
}

// Appends the handle (or none) to the block.
void B2Ref_append(REBSER *blk, REBHOB *hob) {
	RXIARG arg = {0};
	if (hob) B2Ref_to_arg(hob, &arg);
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, hob ? RXT_HANDLE : RXT_NONE);
}

// Called when the handle is released, but also from GC, where the related
// handles and series may be gone already - so only the id may be used here.
int B2Ref_free(void *hndl) {
	REBHOB *hob = (REBHOB*)hndl;
	B2Ref  *ref;

	if (!hob) return 0;
	// A marked handle would not be released.
	UNMARK_HOB(hob);
	if (!B2Ref_is_live(hob)) return 0;
	ref = REF(hob);
	if      (hob->sym == Handle_B2World) b2DestroyWorld(ref->world);
	else if (hob->sym == Handle_B2Body)  b2DestroyBody(ref->body);
	else if (hob->sym == Handle_B2Shape) b2DestroyShape(ref->shape, true);
	else if (hob->sym == Handle_B2Chain) b2DestroyChain(ref->chain);
	else if (hob->sym == Handle_B2Joint) b2DestroyJoint(ref->joint);
	return 0;
}

int B2Ref_mold(REBHOB *hob, REBSER *str) {
	int len;
	if (!str) return 0;
	SERIES_TAIL(str) = 0;
	APPEND_STRING(str, "0#%lx", (unsigned long)(uintptr_t)HOB_DATA(hob));
	return len;
}


//== values ===================================================================

// The value must be finite also as a 32-bit float.
REBOOL B2_get_float(REBCNT type, RXIARG *arg, float *out) {
	switch (type) {
	case RXT_DECIMAL:
	case RXT_PERCENT: *out = (float)arg->dec64; break;
	case RXT_INTEGER: *out = (float)arg->int64; break;
	default: return FALSE;
	}
	return b2IsValidFloat(*out);
}

REBOOL B2_get_vec2(REBCNT type, RXIARG *arg, b2Vec2 *out) {
	if (type != RXT_PAIR) return FALSE;
	out->x = arg->pair.x;
	out->y = arg->pair.y;
	return b2IsValidVec2(*out);
}

// Index of a word in the given range of the `type` words.
REBOOL B2_get_type_word(REBCNT type, RXIARG *arg, REBCNT first, REBCNT last, int *out) {
	REBCNT n;
	if (type != RXT_WORD && type != RXT_LIT_WORD) return FALSE;
	n = RL_FIND_WORD(Box2d_type_words, arg->int32a);
	if (n < first || n > last) return FALSE;
	*out = (int)(n - first);
	return TRUE;
}

// These set the result of the get_path functions.
#define GET_FLOAT(v)   do { *type = RXT_DECIMAL; arg->dec64 = (v); return PE_USE; } while (0)
#define GET_INT(v)     do { *type = RXT_INTEGER; arg->int64 = (v); return PE_USE; } while (0)
#define GET_LOGIC(v)   do { *type = RXT_LOGIC; arg->int32a = (v) ? 1 : 0; return PE_USE; } while (0)
#define GET_VEC2(v)    do { b2Vec2 v_ = (v); *type = RXT_PAIR; arg->pair.x = v_.x; arg->pair.y = v_.y; return PE_USE; } while (0)
#define GET_TYPE(n)    do { *type = RXT_WORD; arg->int64 = 0; arg->int32a = Box2d_type_words[n]; return PE_USE; } while (0)
#define GET_NONE()     do { *type = RXT_NONE; arg->int64 = 0; return PE_USE; } while (0)
#define GET_HANDLE(h)  do { REBHOB *h_ = (REBHOB*)(h); if (!h_) GET_NONE(); *type = RXT_HANDLE; B2Ref_to_arg(h_, arg); return PE_USE; } while (0)
#define GET_BLOCK(b)   do { *type = RXT_BLOCK; arg->series = (b); arg->index = 0; return PE_USE; } while (0)

// These read the new value in the set_path functions. A negative number is not
// a wrong type, but there is no better result for it.
#define SET_FLOAT(f)   if (!B2_get_float(*type, arg, &f)) return PE_BAD_SET_TYPE
#define SET_FLOAT_P(f) if (!B2_get_float(*type, arg, &f) || f < 0.0f) return PE_BAD_SET_TYPE
#define SET_VEC2(v)    if (!B2_get_vec2(*type, arg, &v)) return PE_BAD_SET_TYPE
#define SET_LOGIC_(v)  if (*type != RXT_LOGIC) return PE_BAD_SET_TYPE; v = arg->int32a != 0

static int Get_Data(REBHOB *hob, REBCNT *type, RXIARG *arg) {
	*type = RL_GET_VALUE(REF(hob)->refs, B2_REFS_DATA, arg);
	return PE_USE;
}

static int Set_Data(REBHOB *hob, REBCNT *type, RXIARG *arg) {
	return RL_SET_VALUE(REF(hob)->refs, B2_REFS_DATA, *arg, *type) < 0 ? PE_BAD_SET_TYPE : PE_OK;
}

static void Append_Vec2(REBSER *blk, b2Vec2 v) {
	RXIARG arg = {0};
	arg.pair.x = v.x;
	arg.pair.y = v.y;
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_PAIR);
}

static REBSER* Bounds_Block(b2AABB box) {
	REBSER *blk = RL_MAKE_BLOCK(2);
	Append_Vec2(blk, box.lowerBound);
	Append_Vec2(blk, box.upperBound);
	return blk;
}

// Block with live children of one (or any, when 0) handle type.
static REBSER* Children_Block(REBHOB *hob, REBCNT sym) {
	REBSER *refs = REF(hob)->refs;
	REBSER *blk  = RL_MAKE_BLOCK(SERIES_TAIL(refs));
	RXIARG  arg;
	REBCNT  n;
	for (n = B2_REFS_FIRST; n < SERIES_TAIL(refs); n++) {
		RL_GET_VALUE(refs, n, &arg);
		if (sym && arg.handle.type != sym) continue;
		if (B2Ref_is_live(arg.handle.hob)) B2Ref_append(blk, arg.handle.hob);
	}
	return blk;
}

// Appends the handle, unless the block has it already.
static void Append_Unique(REBSER *blk, REBHOB *hob) {
	RXIARG arg;
	REBCNT n;
	if (!hob) return;
	for (n = 0; n < SERIES_TAIL(blk); n++) {
		RL_GET_VALUE(blk, n, &arg);
		if (arg.handle.hob == hob) return;
	}
	B2Ref_append(blk, hob);
}

// Block with the other shapes of the contacts.
static REBSER* Touching_Block(b2ContactData *data, int count, b2BodyId body) {
	REBSER *blk = RL_MAKE_BLOCK(count);
	int n;
	for (n = 0; n < count; n++) {
		b2ShapeId other = B2_ID_EQUALS(b2Shape_GetBody(data[n].shapeIdA), body) ? data[n].shapeIdB : data[n].shapeIdA;
		Append_Unique(blk, B2Ref_of_shape(other));
	}
	return blk;
}

static int Get_Color(uint32_t color, REBCNT *type, RXIARG *arg) {
	if (!color) GET_NONE();
	*type = RXT_TUPLE;
	CLEARS(arg);
	arg->tuple_len = 3;
	arg->tuple_bytes[0] = (REBYTE)(color >> 16);
	arg->tuple_bytes[1] = (REBYTE)(color >> 8);
	arg->tuple_bytes[2] = (REBYTE)color;
	return PE_USE;
}

static REBOOL Read_Color(REBCNT type, RXIARG *arg, uint32_t *color) {
	if (type == RXT_NONE) { *color = 0; return TRUE; }
	if (type != RXT_TUPLE || arg->tuple_len < 3) return FALSE;
	*color = B2_COLOR_SET
		| ((uint32_t)arg->tuple_bytes[0] << 16)
		| ((uint32_t)arg->tuple_bytes[1] << 8)
		|  (uint32_t)arg->tuple_bytes[2];
	return TRUE;
}


//== b2-world =================================================================

int B2World_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2WorldId id = REF(hob)->world;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	switch (word) {
	case W_BOX2D_ARG_GRAVITY:               GET_VEC2(b2World_GetGravity(id));
	case W_BOX2D_ARG_SLEEPING:              GET_LOGIC(b2World_IsSleepingEnabled(id));
	case W_BOX2D_ARG_CONTINUOUS:            GET_LOGIC(b2World_IsContinuousEnabled(id));
	case W_BOX2D_ARG_BOUNCE_THRESHOLD: GET_FLOAT(b2World_GetRestitutionThreshold(id));
	case W_BOX2D_ARG_HIT_THRESHOLD:         GET_FLOAT(b2World_GetHitEventThreshold(id));
	case W_BOX2D_ARG_MAX_SPEED:             GET_FLOAT(b2World_GetMaxLinearSpeed(id));
	case W_BOX2D_ARG_WORKERS:               GET_INT(b2World_GetWorkerCount(id));
	case W_BOX2D_ARG_AWAKE_COUNT:           GET_INT(b2World_GetAwakeBodyCount(id));
	case W_BOX2D_ARG_CONTACT_COUNT:         GET_INT(b2World_GetCounters(id).contactCount);
	case W_BOX2D_ARG_BODIES:                GET_BLOCK(Children_Block(hob, Handle_B2Body));
	case W_BOX2D_ARG_JOINTS:                GET_BLOCK(Children_Block(hob, Handle_B2Joint));
	case W_BOX2D_ARG_BOUNDS:
		if (b2World_GetCounters(id).shapeCount == 0) GET_NONE();
		GET_BLOCK(Bounds_Block(b2World_GetBounds(id)));
	case W_BOX2D_ARG_STEP_TIME:
		*type = RXT_TIME;
		arg->int64 = (i64)(b2World_GetProfile(id).step * 1000000.0); // ms to ns
		return PE_USE;
	case W_BOX2D_ARG_DATA:                  return Get_Data(hob, type, arg);
	}
	return PE_BAD_SELECT;
}

int B2World_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2WorldId id = REF(hob)->world;
	b2Vec2 v;
	float  f;
	bool   b;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	switch (word) {
	case W_BOX2D_ARG_GRAVITY:               SET_VEC2(v);    b2World_SetGravity(id, v); break;
	case W_BOX2D_ARG_SLEEPING:              SET_LOGIC_(b);  b2World_EnableSleeping(id, b); break;
	case W_BOX2D_ARG_CONTINUOUS:            SET_LOGIC_(b);  b2World_EnableContinuous(id, b); break;
	case W_BOX2D_ARG_BOUNCE_THRESHOLD: SET_FLOAT_P(f); b2World_SetRestitutionThreshold(id, f); break;
	case W_BOX2D_ARG_HIT_THRESHOLD:         SET_FLOAT_P(f); b2World_SetHitEventThreshold(id, f); break;
	case W_BOX2D_ARG_MAX_SPEED:
		SET_FLOAT_P(f);
		if (f == 0.0f) return PE_BAD_SET_TYPE;
		b2World_SetMaxLinearSpeed(id, f);
		break;
	case W_BOX2D_ARG_DATA: return Set_Data(hob, type, arg);
	default: return PE_BAD_SET;
	}
	return PE_OK;
}


//== b2-body ==================================================================

int B2Body_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2BodyId id = REF(hob)->body;
	REBSER  *blk;
	int      n, count;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (!word) return PE_BAD_SELECT;
	if (word == W_BOX2D_ARG_DATA) return Get_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) GET_NONE();

	switch (word) {
	case W_BOX2D_ARG_TYPE:             GET_TYPE(W_BOX2D_TYPE_STATIC + b2Body_GetType(id));
	case W_BOX2D_ARG_POSITION:         GET_VEC2(b2ToVec2(b2Body_GetPosition(id)));
	case W_BOX2D_ARG_ANGLE:            GET_FLOAT(b2Rot_GetAngle(b2Body_GetRotation(id)));
	case W_BOX2D_ARG_LINEAR_VELOCITY:  GET_VEC2(b2Body_GetLinearVelocity(id));
	case W_BOX2D_ARG_ANGULAR_VELOCITY: GET_FLOAT(b2Body_GetAngularVelocity(id));
	case W_BOX2D_ARG_LINEAR_DAMPING:   GET_FLOAT(b2Body_GetLinearDamping(id));
	case W_BOX2D_ARG_ANGULAR_DAMPING:  GET_FLOAT(b2Body_GetAngularDamping(id));
	case W_BOX2D_ARG_GRAVITY_SCALE:    GET_FLOAT(b2Body_GetGravityScale(id));
	case W_BOX2D_ARG_MASS:             GET_FLOAT(b2Body_GetMass(id));
	case W_BOX2D_ARG_INERTIA:          GET_FLOAT(b2Body_GetRotationalInertia(id));
	case W_BOX2D_ARG_CENTER:           GET_VEC2(b2ToVec2(b2Body_GetWorldCenter(id)));
	case W_BOX2D_ARG_AWAKE:            GET_LOGIC(b2Body_IsAwake(id));
	case W_BOX2D_ARG_SLEEPING:         GET_LOGIC(b2Body_IsSleepingEnabled(id));
	case W_BOX2D_ARG_SLEEP_THRESHOLD:  GET_FLOAT(b2Body_GetSleepThreshold(id));
	case W_BOX2D_ARG_ENABLED:          GET_LOGIC(b2Body_IsEnabled(id));
	case W_BOX2D_ARG_BULLET:           GET_LOGIC(b2Body_IsBullet(id));
	case W_BOX2D_ARG_FIXED_ROTATION:   GET_LOGIC(b2Body_GetMotionLocks(id).angularZ);
	case W_BOX2D_ARG_SHAPES:           GET_BLOCK(Children_Block(hob, 0));
	case W_BOX2D_ARG_WORLD:            GET_HANDLE(b2World_GetUserData(REF(hob)->world));
	case W_BOX2D_ARG_BOUNDS:
		if (b2Body_GetShapeCount(id) == 0) GET_NONE();
		GET_BLOCK(Bounds_Block(b2Body_ComputeBounds(id)));
	case W_BOX2D_ARG_JOINTS: {
		b2JointId *joints;
		count  = b2Body_GetJointCount(id);
		blk    = RL_MAKE_BLOCK(count);
		joints = count ? malloc(count * sizeof(b2JointId)) : NULL;
		if (joints) {
			count = b2Body_GetJoints(id, joints, count);
			for (n = 0; n < count; n++) B2Ref_append(blk, (REBHOB*)b2Joint_GetUserData(joints[n]));
			free(joints);
		}
		GET_BLOCK(blk);
	}
	case W_BOX2D_ARG_TOUCHING: {
		b2ContactData *data;
		count = b2Body_GetContactCapacity(id);
		data  = count ? malloc(count * sizeof(b2ContactData)) : NULL;
		blk   = Touching_Block(data, data ? b2Body_GetContactData(id, data, count) : 0, id);
		free(data);
		GET_BLOCK(blk);
	}
	}
	return PE_BAD_SELECT;
}

int B2Body_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2BodyId id = REF(hob)->body;
	b2Vec2 v;
	float  f;
	bool   b;
	int    n;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (word == W_BOX2D_ARG_DATA) return Set_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) return PE_BAD_SET;

	switch (word) {
	case W_BOX2D_ARG_TYPE:
		if (!B2_get_type_word(*type, arg, W_BOX2D_TYPE_STATIC, W_BOX2D_TYPE_DYNAMIC, &n)) return PE_BAD_SET_TYPE;
		b2Body_SetType(id, (b2BodyType)n);
		break;
	// A sleeping body would stay in the air when moved.
	case W_BOX2D_ARG_POSITION:
		SET_VEC2(v);
		b2Body_SetTransform(id, b2ToPos(v), b2Body_GetRotation(id));
		b2Body_SetAwake(id, true);
		break;
	case W_BOX2D_ARG_ANGLE:
		SET_FLOAT(f);
		b2Body_SetTransform(id, b2Body_GetPosition(id), b2MakeRot(f));
		b2Body_SetAwake(id, true);
		break;
	case W_BOX2D_ARG_LINEAR_VELOCITY:  SET_VEC2(v);    b2Body_SetLinearVelocity(id, v); break;
	case W_BOX2D_ARG_ANGULAR_VELOCITY: SET_FLOAT(f);   b2Body_SetAngularVelocity(id, f); break;
	case W_BOX2D_ARG_LINEAR_DAMPING:   SET_FLOAT_P(f); b2Body_SetLinearDamping(id, f); break;
	case W_BOX2D_ARG_ANGULAR_DAMPING:  SET_FLOAT_P(f); b2Body_SetAngularDamping(id, f); break;
	case W_BOX2D_ARG_GRAVITY_SCALE:    SET_FLOAT(f);   b2Body_SetGravityScale(id, f); break;
	case W_BOX2D_ARG_AWAKE:            SET_LOGIC_(b);  b2Body_SetAwake(id, b); break;
	case W_BOX2D_ARG_SLEEPING:         SET_LOGIC_(b);  b2Body_EnableSleeping(id, b); break;
	case W_BOX2D_ARG_SLEEP_THRESHOLD:  SET_FLOAT_P(f); b2Body_SetSleepThreshold(id, f); break;
	case W_BOX2D_ARG_ENABLED:          SET_LOGIC_(b);  if (b) b2Body_Enable(id); else b2Body_Disable(id); break;
	case W_BOX2D_ARG_BULLET:           SET_LOGIC_(b);  b2Body_SetBullet(id, b); break;
	case W_BOX2D_ARG_FIXED_ROTATION: {
		b2MotionLocks locks = b2Body_GetMotionLocks(id);
		SET_LOGIC_(b);
		locks.angularZ = b;
		b2Body_SetMotionLocks(id, locks);
		break;
	}
	default: return PE_BAD_SET;
	}
	return PE_OK;
}


//== b2-shape =================================================================

int B2Shape_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2ShapeId id = REF(hob)->shape;
	b2ShapeType kind;
	REBSER *blk;
	int     n, count;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (!word) return PE_BAD_SELECT;
	if (word == W_BOX2D_ARG_DATA) return Get_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) GET_NONE();
	kind = b2Shape_GetType(id);

	switch (word) {
	case W_BOX2D_ARG_TYPE:               GET_TYPE(W_BOX2D_TYPE_CIRCLE + kind);
	case W_BOX2D_ARG_BODY:               GET_HANDLE(b2Body_GetUserData(b2Shape_GetBody(id)));
	case W_BOX2D_ARG_DENSITY:            GET_FLOAT(b2Shape_GetDensity(id));
	case W_BOX2D_ARG_FRICTION:           GET_FLOAT(b2Shape_GetFriction(id));
	case W_BOX2D_ARG_RESTITUTION:        GET_FLOAT(b2Shape_GetRestitution(id));
	case W_BOX2D_ARG_ROLLING: GET_FLOAT(b2Shape_GetSurfaceMaterial(id).rollingResistance);
	case W_BOX2D_ARG_TANGENT_SPEED:      GET_FLOAT(b2Shape_GetSurfaceMaterial(id).tangentSpeed);
	case W_BOX2D_ARG_COLOR:              return Get_Color(b2Shape_GetSurfaceMaterial(id).customColor, type, arg);
	case W_BOX2D_ARG_CATEGORY:           GET_INT((i64)b2Shape_GetFilter(id).categoryBits);
	case W_BOX2D_ARG_MASK:               GET_INT((i64)b2Shape_GetFilter(id).maskBits);
	case W_BOX2D_ARG_GROUP:              GET_INT(b2Shape_GetFilter(id).groupIndex);
	case W_BOX2D_ARG_SENSOR:             GET_LOGIC(b2Shape_IsSensor(id));
	case W_BOX2D_ARG_CONTACT_EVENTS:     GET_LOGIC(b2Shape_AreContactEventsEnabled(id));
	case W_BOX2D_ARG_HIT_EVENTS:         GET_LOGIC(b2Shape_AreHitEventsEnabled(id));
	case W_BOX2D_ARG_SENSOR_EVENTS:      GET_LOGIC(b2Shape_AreSensorEventsEnabled(id));
	case W_BOX2D_ARG_BOUNDS:             GET_BLOCK(Bounds_Block(b2Shape_GetBounds(id)));
	case W_BOX2D_ARG_RADIUS:
		if (kind == b2_circleShape)  GET_FLOAT(b2Shape_GetCircle(id).radius);
		if (kind == b2_capsuleShape) GET_FLOAT(b2Shape_GetCapsule(id).radius);
		if (kind == b2_polygonShape) GET_FLOAT(b2Shape_GetPolygon(id).radius);
		GET_FLOAT(0.0);
	case W_BOX2D_ARG_CENTER:
		if (kind == b2_circleShape)  GET_VEC2(b2Shape_GetCircle(id).center);
		if (kind == b2_polygonShape) GET_VEC2(b2Shape_GetPolygon(id).centroid);
		GET_NONE();
	case W_BOX2D_ARG_POINTS:
		if (kind == b2_circleShape) GET_NONE();
		blk = RL_MAKE_BLOCK(B2_MAX_POLYGON_VERTICES);
		if (kind == b2_polygonShape) {
			b2Polygon polygon = b2Shape_GetPolygon(id);
			for (n = 0; n < polygon.count; n++) Append_Vec2(blk, polygon.vertices[n]);
		}
		else if (kind == b2_capsuleShape) {
			b2Capsule capsule = b2Shape_GetCapsule(id);
			Append_Vec2(blk, capsule.center1);
			Append_Vec2(blk, capsule.center2);
		}
		else {
			b2Segment segment = b2Shape_GetSegment(id);
			Append_Vec2(blk, segment.point1);
			Append_Vec2(blk, segment.point2);
		}
		GET_BLOCK(blk);
	case W_BOX2D_ARG_TOUCHING:
		if (b2Shape_IsSensor(id)) {
			b2ShapeId *visitors;
			count    = b2Shape_GetSensorCapacity(id);
			blk      = RL_MAKE_BLOCK(count);
			visitors = count ? malloc(count * sizeof(b2ShapeId)) : NULL;
			if (visitors) {
				count = b2Shape_GetSensorData(id, visitors, count);
				for (n = 0; n < count; n++) Append_Unique(blk, B2Ref_of_shape(visitors[n]));
				free(visitors);
			}
		}
		else {
			b2ContactData *data;
			count = b2Shape_GetContactCapacity(id);
			data  = count ? malloc(count * sizeof(b2ContactData)) : NULL;
			blk   = Touching_Block(data, data ? b2Shape_GetContactData(id, data, count) : 0, b2Shape_GetBody(id));
			free(data);
		}
		GET_BLOCK(blk);
	}
	return PE_BAD_SELECT;
}

int B2Shape_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2ShapeId id = REF(hob)->shape;
	b2SurfaceMaterial material;
	b2Filter filter;
	float f;
	bool  b;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (word == W_BOX2D_ARG_DATA) return Set_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) return PE_BAD_SET;

	switch (word) {
	case W_BOX2D_ARG_DENSITY:        SET_FLOAT_P(f); b2Shape_SetDensity(id, f, true); break;
	case W_BOX2D_ARG_FRICTION:       SET_FLOAT_P(f); b2Shape_SetFriction(id, f); break;
	case W_BOX2D_ARG_RESTITUTION:    SET_FLOAT_P(f); b2Shape_SetRestitution(id, f); break;
	case W_BOX2D_ARG_CONTACT_EVENTS: SET_LOGIC_(b);  b2Shape_EnableContactEvents(id, b); break;
	case W_BOX2D_ARG_HIT_EVENTS:     SET_LOGIC_(b);  b2Shape_EnableHitEvents(id, b); break;
	case W_BOX2D_ARG_SENSOR_EVENTS:  SET_LOGIC_(b);  b2Shape_EnableSensorEvents(id, b); break;

	case W_BOX2D_ARG_ROLLING:
	case W_BOX2D_ARG_TANGENT_SPEED:
	case W_BOX2D_ARG_COLOR:
		material = b2Shape_GetSurfaceMaterial(id);
		if (word == W_BOX2D_ARG_ROLLING) { SET_FLOAT_P(f); material.rollingResistance = f; }
		else if (word == W_BOX2D_ARG_TANGENT_SPEED) { SET_FLOAT(f);   material.tangentSpeed = f; }
		else if (!Read_Color(*type, arg, &material.customColor)) return PE_BAD_SET_TYPE;
		b2Shape_SetSurfaceMaterial(id, &material);
		break;

	case W_BOX2D_ARG_CATEGORY:
	case W_BOX2D_ARG_MASK:
	case W_BOX2D_ARG_GROUP:
		if (*type != RXT_INTEGER) return PE_BAD_SET_TYPE;
		filter = b2Shape_GetFilter(id);
		if      (word == W_BOX2D_ARG_CATEGORY) filter.categoryBits = arg->uint64;
		else if (word == W_BOX2D_ARG_MASK)     filter.maskBits     = arg->uint64;
		else {
			if (arg->int64 < MIN_I32 || arg->int64 > MAX_I32) return PE_BAD_SET_TYPE;
			filter.groupIndex = (int)arg->int64;
		}
		b2Shape_SetFilter(id, filter);
		break;
	default: return PE_BAD_SET;
	}
	return PE_OK;
}


//== b2-chain =================================================================

int B2Chain_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2ChainId  id = REF(hob)->chain;
	b2ShapeId *segments, first;
	REBSER    *blk;
	int        n, count;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (!word) return PE_BAD_SELECT;
	if (word == W_BOX2D_ARG_DATA) return Get_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) GET_NONE();
	if (1 != b2Chain_GetSegments(id, &first, 1)) GET_NONE();

	switch (word) {
	case W_BOX2D_ARG_BODY:          GET_HANDLE(b2Body_GetUserData(b2Shape_GetBody(first)));
	case W_BOX2D_ARG_FRICTION:      GET_FLOAT(b2Chain_GetSurfaceMaterial(id, 0).friction);
	case W_BOX2D_ARG_RESTITUTION:   GET_FLOAT(b2Chain_GetSurfaceMaterial(id, 0).restitution);
	case W_BOX2D_ARG_COLOR:         return Get_Color(b2Chain_GetSurfaceMaterial(id, 0).customColor, type, arg);
	case W_BOX2D_ARG_CATEGORY:      GET_INT((i64)b2Shape_GetFilter(first).categoryBits);
	case W_BOX2D_ARG_MASK:          GET_INT((i64)b2Shape_GetFilter(first).maskBits);
	case W_BOX2D_ARG_GROUP:         GET_INT(b2Shape_GetFilter(first).groupIndex);
	case W_BOX2D_ARG_SENSOR_EVENTS: GET_LOGIC(b2Shape_AreSensorEventsEnabled(first));
	case W_BOX2D_ARG_POINTS:
		count    = b2Chain_GetSegmentCount(id);
		blk      = RL_MAKE_BLOCK(count + 1);
		segments = malloc(count * sizeof(b2ShapeId));
		if (segments) {
			count = b2Chain_GetSegments(id, segments, count);
			for (n = 0; n < count; n++) {
				b2Segment segment = b2Shape_GetChainSegment(segments[n]).segment;
				if (n == 0) Append_Vec2(blk, segment.point1);
				Append_Vec2(blk, segment.point2);
			}
			free(segments);
		}
		GET_BLOCK(blk);
	}
	return PE_BAD_SELECT;
}

int B2Chain_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2ChainId id = REF(hob)->chain;
	b2SurfaceMaterial material;
	float f;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (word == W_BOX2D_ARG_DATA) return Set_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) return PE_BAD_SET;
	material = b2Chain_GetSurfaceMaterial(id, 0);

	switch (word) {
	case W_BOX2D_ARG_FRICTION:    SET_FLOAT_P(f); material.friction = f; break;
	case W_BOX2D_ARG_RESTITUTION: SET_FLOAT_P(f); material.restitution = f; break;
	case W_BOX2D_ARG_COLOR:
		if (!Read_Color(*type, arg, &material.customColor)) return PE_BAD_SET_TYPE;
		break;
	default: return PE_BAD_SET;
	}
	b2Chain_SetAllSurfaceMaterials(id, &material);
	return PE_OK;
}


//== b2-joint =================================================================

// Dispatches a call to the joint types which support it.
#define IS_DISTANCE  (kind == b2_distanceJoint)
#define IS_MOTOR     (kind == b2_motorJoint)
#define IS_PRISMATIC (kind == b2_prismaticJoint)
#define IS_REVOLUTE  (kind == b2_revoluteJoint)
#define IS_WELD      (kind == b2_weldJoint)
#define IS_WHEEL     (kind == b2_wheelJoint)

#define GET_DPRW(GET, fn) /* distance, prismatic, revolute, wheel */ \
	if (IS_DISTANCE)  GET(b2DistanceJoint_##fn(id));  \
	if (IS_PRISMATIC) GET(b2PrismaticJoint_##fn(id)); \
	if (IS_REVOLUTE)  GET(b2RevoluteJoint_##fn(id));  \
	if (IS_WHEEL)     GET(b2WheelJoint_##fn(id));     \
	GET_NONE()

#define SET_DPRW(fn, v) \
	if      (IS_DISTANCE)  b2DistanceJoint_##fn(id, v);  \
	else if (IS_PRISMATIC) b2PrismaticJoint_##fn(id, v); \
	else if (IS_REVOLUTE)  b2RevoluteJoint_##fn(id, v);  \
	else if (IS_WHEEL)     b2WheelJoint_##fn(id, v);     \
	else return PE_BAD_SET

#define GET_WELD_MOTOR(fn) \
	if (IS_WELD)  GET_FLOAT(b2WeldJoint_##fn(id));  \
	if (IS_MOTOR) GET_FLOAT(b2MotorJoint_##fn(id)); \
	GET_NONE()

#define SET_WELD_MOTOR(fn) \
	SET_FLOAT_P(f); \
	if      (IS_WELD)  b2WeldJoint_##fn(id, f);  \
	else if (IS_MOTOR) b2MotorJoint_##fn(id, f); \
	else return PE_BAD_SET

#define GET_MOTOR(GET, fn) if (IS_MOTOR) GET(b2MotorJoint_##fn(id)); GET_NONE()

int B2Joint_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2JointId   id = REF(hob)->joint;
	b2JointType kind;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (!word) return PE_BAD_SELECT;
	if (word == W_BOX2D_ARG_DATA) return Get_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) GET_NONE();
	kind = b2Joint_GetType(id);

	switch (word) {
	case W_BOX2D_ARG_TYPE:
		switch (kind) {
		case b2_distanceJoint:  GET_TYPE(W_BOX2D_TYPE_DISTANCE);
		case b2_filterJoint:    GET_TYPE(W_BOX2D_TYPE_FILTER);
		case b2_motorJoint:     GET_TYPE(W_BOX2D_TYPE_MOTOR);
		case b2_prismaticJoint: GET_TYPE(W_BOX2D_TYPE_PRISMATIC);
		case b2_revoluteJoint:  GET_TYPE(W_BOX2D_TYPE_REVOLUTE);
		case b2_weldJoint:      GET_TYPE(W_BOX2D_TYPE_WELD);
		case b2_wheelJoint:     GET_TYPE(W_BOX2D_TYPE_WHEEL);
		default: GET_NONE();
		}
	case W_BOX2D_ARG_WORLD:            GET_HANDLE(b2World_GetUserData(REF(hob)->world));
	case W_BOX2D_ARG_BODY_A:           GET_HANDLE(b2Body_GetUserData(b2Joint_GetBodyA(id)));
	case W_BOX2D_ARG_BODY_B:           GET_HANDLE(b2Body_GetUserData(b2Joint_GetBodyB(id)));
	case W_BOX2D_ARG_ANCHOR_A:         GET_VEC2(b2ToVec2(b2Body_GetWorldPoint(b2Joint_GetBodyA(id), b2Joint_GetLocalFrameA(id).p)));
	case W_BOX2D_ARG_ANCHOR_B:         GET_VEC2(b2ToVec2(b2Body_GetWorldPoint(b2Joint_GetBodyB(id), b2Joint_GetLocalFrameB(id).p)));
	case W_BOX2D_ARG_COLLIDE:          GET_LOGIC(b2Joint_GetCollideConnected(id));
	case W_BOX2D_ARG_FORCE:            GET_VEC2(b2Joint_GetConstraintForce(id));
	case W_BOX2D_ARG_TORQUE:           GET_FLOAT(b2Joint_GetConstraintTorque(id));
	case W_BOX2D_ARG_FORCE_THRESHOLD:  GET_FLOAT(b2Joint_GetForceThreshold(id));
	case W_BOX2D_ARG_TORQUE_THRESHOLD: GET_FLOAT(b2Joint_GetTorqueThreshold(id));

	case W_BOX2D_ARG_VALUE:
		if (IS_DISTANCE)  GET_FLOAT(b2DistanceJoint_GetCurrentLength(id));
		if (IS_PRISMATIC) GET_FLOAT(b2PrismaticJoint_GetCurrentTranslation(id));
		if (IS_REVOLUTE)  GET_FLOAT(b2RevoluteJoint_GetCurrentAngle(id));
		GET_NONE();
	case W_BOX2D_ARG_SPEED:
		if (IS_PRISMATIC) GET_FLOAT(b2PrismaticJoint_GetCurrentSpeed(id));
		if (IS_REVOLUTE)  GET_FLOAT(b2RevoluteJoint_GetCurrentSpeed(id));
		GET_NONE();
	case W_BOX2D_ARG_LENGTH:
		if (IS_DISTANCE)  GET_FLOAT(b2DistanceJoint_GetRestLength(id));
		GET_NONE();
	case W_BOX2D_ARG_TARGET:
		if (IS_PRISMATIC) GET_FLOAT(b2PrismaticJoint_GetTargetTranslation(id));
		if (IS_REVOLUTE)  GET_FLOAT(b2RevoluteJoint_GetTargetAngle(id));
		GET_NONE();
	case W_BOX2D_ARG_MAX_MOTOR:
		if (IS_DISTANCE)  GET_FLOAT(b2DistanceJoint_GetMaxMotorForce(id));
		if (IS_PRISMATIC) GET_FLOAT(b2PrismaticJoint_GetMaxMotorForce(id));
		if (IS_REVOLUTE)  GET_FLOAT(b2RevoluteJoint_GetMaxMotorTorque(id));
		if (IS_WHEEL)     GET_FLOAT(b2WheelJoint_GetMaxMotorTorque(id));
		GET_NONE();
	case W_BOX2D_ARG_SPRING:      GET_DPRW(GET_LOGIC, IsSpringEnabled);
	case W_BOX2D_ARG_HERTZ:       GET_DPRW(GET_FLOAT, GetSpringHertz);
	case W_BOX2D_ARG_DAMPING:     GET_DPRW(GET_FLOAT, GetSpringDampingRatio);
	case W_BOX2D_ARG_LIMIT:       GET_DPRW(GET_LOGIC, IsLimitEnabled);
	case W_BOX2D_ARG_LOWER:       GET_DPRW(GET_FLOAT, GetLowerLimit);
	case W_BOX2D_ARG_UPPER:       GET_DPRW(GET_FLOAT, GetUpperLimit);
	case W_BOX2D_ARG_MOTOR:       GET_DPRW(GET_LOGIC, IsMotorEnabled);
	case W_BOX2D_ARG_MOTOR_SPEED: GET_DPRW(GET_FLOAT, GetTargetMotorSpeed);

	case W_BOX2D_ARG_LINEAR_HERTZ:      GET_WELD_MOTOR(GetLinearHertz);
	case W_BOX2D_ARG_LINEAR_DAMPING:    GET_WELD_MOTOR(GetLinearDampingRatio);
	case W_BOX2D_ARG_ANGULAR_HERTZ:     GET_WELD_MOTOR(GetAngularHertz);
	case W_BOX2D_ARG_ANGULAR_DAMPING:   GET_WELD_MOTOR(GetAngularDampingRatio);

	case W_BOX2D_ARG_LINEAR_VELOCITY:   GET_MOTOR(GET_VEC2,  GetLinearVelocity);
	case W_BOX2D_ARG_ANGULAR_VELOCITY:  GET_MOTOR(GET_FLOAT, GetAngularVelocity);
	case W_BOX2D_ARG_MAX_FORCE:         GET_MOTOR(GET_FLOAT, GetMaxVelocityForce);
	case W_BOX2D_ARG_MAX_TORQUE:        GET_MOTOR(GET_FLOAT, GetMaxVelocityTorque);
	case W_BOX2D_ARG_SPRING_FORCE:  GET_MOTOR(GET_FLOAT, GetMaxSpringForce);
	case W_BOX2D_ARG_SPRING_TORQUE: GET_MOTOR(GET_FLOAT, GetMaxSpringTorque);
	}
	return PE_BAD_SELECT;
}

static int Set_Joint_Field(b2JointId id, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2JointType kind = b2Joint_GetType(id);
	b2Transform frame;
	b2Vec2 v;
	float  f, lower, upper;
	bool   b;

	switch (word) {
	case W_BOX2D_ARG_ANCHOR_A:
		SET_VEC2(v);
		frame   = b2Joint_GetLocalFrameA(id);
		frame.p = b2Body_GetLocalPoint(b2Joint_GetBodyA(id), b2ToPos(v));
		b2Joint_SetLocalFrameA(id, frame);
		break;
	case W_BOX2D_ARG_ANCHOR_B:
		SET_VEC2(v);
		frame   = b2Joint_GetLocalFrameB(id);
		frame.p = b2Body_GetLocalPoint(b2Joint_GetBodyB(id), b2ToPos(v));
		b2Joint_SetLocalFrameB(id, frame);
		break;
	case W_BOX2D_ARG_COLLIDE:          SET_LOGIC_(b);  b2Joint_SetCollideConnected(id, b); break;
	case W_BOX2D_ARG_FORCE_THRESHOLD:  SET_FLOAT_P(f); b2Joint_SetForceThreshold(id, f); break;
	case W_BOX2D_ARG_TORQUE_THRESHOLD: SET_FLOAT_P(f); b2Joint_SetTorqueThreshold(id, f); break;

	case W_BOX2D_ARG_LENGTH:
		SET_FLOAT_P(f);
		if (!IS_DISTANCE) return PE_BAD_SET;
		b2DistanceJoint_SetRestLength(id, f);
		break;
	case W_BOX2D_ARG_TARGET:
		SET_FLOAT(f);
		if      (IS_PRISMATIC) b2PrismaticJoint_SetTargetTranslation(id, f);
		else if (IS_REVOLUTE)  b2RevoluteJoint_SetTargetAngle(id, f);
		else return PE_BAD_SET;
		break;
	case W_BOX2D_ARG_LOWER:
	case W_BOX2D_ARG_UPPER:
		SET_FLOAT(f);
		if      (IS_DISTANCE)  { lower = b2DistanceJoint_GetLowerLimit(id);  upper = b2DistanceJoint_GetUpperLimit(id);  }
		else if (IS_PRISMATIC) { lower = b2PrismaticJoint_GetLowerLimit(id); upper = b2PrismaticJoint_GetUpperLimit(id); }
		else if (IS_REVOLUTE)  { lower = b2RevoluteJoint_GetLowerLimit(id);  upper = b2RevoluteJoint_GetUpperLimit(id);  }
		else if (IS_WHEEL)     { lower = b2WheelJoint_GetLowerLimit(id);     upper = b2WheelJoint_GetUpperLimit(id);     }
		else return PE_BAD_SET;
		if (word == W_BOX2D_ARG_LOWER) { lower = f; upper = MAX(upper, f); }
		else                           { upper = f; lower = MIN(lower, f); }
		if      (IS_DISTANCE)  b2DistanceJoint_SetLimits(id, lower, upper);
		else if (IS_PRISMATIC) b2PrismaticJoint_SetLimits(id, lower, upper);
		else if (IS_REVOLUTE)  b2RevoluteJoint_SetLimits(id, lower, upper);
		else                   b2WheelJoint_SetLimits(id, lower, upper);
		break;
	case W_BOX2D_ARG_MAX_MOTOR:
		SET_FLOAT_P(f);
		if      (IS_DISTANCE)  b2DistanceJoint_SetMaxMotorForce(id, f);
		else if (IS_PRISMATIC) b2PrismaticJoint_SetMaxMotorForce(id, f);
		else if (IS_REVOLUTE)  b2RevoluteJoint_SetMaxMotorTorque(id, f);
		else if (IS_WHEEL)     b2WheelJoint_SetMaxMotorTorque(id, f);
		else return PE_BAD_SET;
		break;
	case W_BOX2D_ARG_SPRING:      SET_LOGIC_(b);  SET_DPRW(EnableSpring, b); break;
	case W_BOX2D_ARG_HERTZ:       SET_FLOAT_P(f); SET_DPRW(SetSpringHertz, f); break;
	case W_BOX2D_ARG_DAMPING:     SET_FLOAT_P(f); SET_DPRW(SetSpringDampingRatio, f); break;
	case W_BOX2D_ARG_LIMIT:       SET_LOGIC_(b);  SET_DPRW(EnableLimit, b); break;
	case W_BOX2D_ARG_MOTOR:       SET_LOGIC_(b);  SET_DPRW(EnableMotor, b); break;
	case W_BOX2D_ARG_MOTOR_SPEED: SET_FLOAT(f);   SET_DPRW(SetTargetMotorSpeed, f); break;

	case W_BOX2D_ARG_LINEAR_HERTZ:    SET_WELD_MOTOR(SetLinearHertz); break;
	case W_BOX2D_ARG_LINEAR_DAMPING:  SET_WELD_MOTOR(SetLinearDampingRatio); break;
	case W_BOX2D_ARG_ANGULAR_HERTZ:   SET_WELD_MOTOR(SetAngularHertz); break;
	case W_BOX2D_ARG_ANGULAR_DAMPING: SET_WELD_MOTOR(SetAngularDampingRatio); break;

	case W_BOX2D_ARG_LINEAR_VELOCITY:
	case W_BOX2D_ARG_ANGULAR_VELOCITY:
	case W_BOX2D_ARG_MAX_FORCE:
	case W_BOX2D_ARG_MAX_TORQUE:
	case W_BOX2D_ARG_SPRING_FORCE:
	case W_BOX2D_ARG_SPRING_TORQUE:
		if (!IS_MOTOR) return PE_BAD_SET;
		switch (word) {
		case W_BOX2D_ARG_LINEAR_VELOCITY:   SET_VEC2(v);    b2MotorJoint_SetLinearVelocity(id, v); break;
		case W_BOX2D_ARG_ANGULAR_VELOCITY:  SET_FLOAT(f);   b2MotorJoint_SetAngularVelocity(id, f); break;
		case W_BOX2D_ARG_MAX_FORCE:         SET_FLOAT_P(f); b2MotorJoint_SetMaxVelocityForce(id, f); break;
		case W_BOX2D_ARG_MAX_TORQUE:        SET_FLOAT_P(f); b2MotorJoint_SetMaxVelocityTorque(id, f); break;
		case W_BOX2D_ARG_SPRING_FORCE:  SET_FLOAT_P(f); b2MotorJoint_SetMaxSpringForce(id, f); break;
		case W_BOX2D_ARG_SPRING_TORQUE: SET_FLOAT_P(f); b2MotorJoint_SetMaxSpringTorque(id, f); break;
		}
		break;
	default: return PE_BAD_SET;
	}
	return PE_OK;
}

int B2Joint_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	b2JointId id = REF(hob)->joint;
	int result;

	word = RL_FIND_WORD(Box2d_arg_words, word);
	if (word == W_BOX2D_ARG_DATA) return Set_Data(hob, type, arg);
	if (!B2Ref_is_live(hob)) return PE_BAD_SET;

	result = Set_Joint_Field(id, word, type, arg);
	// Sleeping bodies would not notice the change.
	if (result == PE_OK) b2Joint_WakeBodies(id);
	return result;
}
