//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Box2D extension
// SPDX-License-Identifier: MIT
// =============================================================================
// Commands of the Box2D extension.
//
// Box2D checks its input only by assertions, which are not compiled in its
// release builds. So everything coming from Rebol must be checked here.
//

#include "gen-box2d.h"
#include <stdlib.h>
#include <math.h>

#define MAX_OPTIONS 48

// The REF of a handle argument which was already checked by ARG_IS_LIVE.
#define ARG_REF(n)         ((B2Ref*)HOB_DATA(RXA_HANDLE_CONTEXT(frm, n)))
#define ARG_IS_LIVE(n, t)  (FRM_IS_HANDLE(n, t) && B2Ref_is_live(RXA_HANDLE_CONTEXT(frm, n)))

#define ASSERT_WORLD(n)    if (!ARG_IS_LIVE(n, Handle_B2World)) RETURN_BAD_ARGS(ERR_NO_WORLD)
#define ASSERT_BODY(n)     if (!ARG_IS_LIVE(n, Handle_B2Body))  RETURN_BAD_ARGS(ERR_NO_BODY)
#define ASSERT_VEC2(n, v)  if (!B2_get_vec2(RXA_TYPE(frm, n), &RXA_ARG(frm, n), &v)) RETURN_ERROR_ID("script", "invalid-arg", n)
#define ASSERT_FLOAT(n, f) if (!B2_get_float(RXA_TYPE(frm, n), &RXA_ARG(frm, n), &f)) RETURN_ERROR_ID("script", "invalid-arg", n)
#define ASSERT_FLOAT_P(n, f) if (!B2_get_float(RXA_TYPE(frm, n), &RXA_ARG(frm, n), &f) || f < 0.0f) RETURN_ERROR_ID("script", "invalid-arg", n)

#define RETURN_BLOCK(blk) \
	do { RXA_SERIES(frm, 1) = (blk); RXA_INDEX(frm, 1) = 0; RXA_TYPE(frm, 1) = RXT_BLOCK; return RXR_VALUE; } while (0)

static const char* ERR_NO_WORLD     = "Not a valid b2-world handle!";
static const char* ERR_NO_BODY      = "Not a valid b2-body handle!";
static const char* ERR_NO_HANDLE    = "Failed to create a Box2D handle!";
static const char* ERR_NO_MEMORY    = "Not enough memory!";
static const char* ERR_MAKE_WORLD   = "Failed to create the world (there may be too many of them)!";
static const char* ERR_MAKE_BODY    = "Failed to create the body!";
static const char* ERR_MAKE_SHAPE   = "Failed to create the shape!";
static const char* ERR_MAKE_CHAIN   = "Failed to create the chain!";
static const char* ERR_MAKE_JOINT   = "Failed to create the joint!";
static const char* ERR_OPTIONS      = "Too many options!";
static const char* ERR_POINTS       = "Points must be pairs or a vector with x/y values!";
static const char* ERR_POLYGON      = "Points do not make a convex polygon (3 to 8 points, not in a line)!";
static const char* ERR_CHAIN        = "A chain needs at least 2 points (3 in a loop)!";
static const char* ERR_CHAIN_CLOSE  = "Points of the chain are too close!";
static const char* ERR_SEGMENT      = "Points of the segment are too close!";
static const char* ERR_SIZE         = "Size of the shape is too small!";
static const char* ERR_JOINT_BODIES = "A joint needs two different bodies of the same world!";
static const char* ERR_JOINT_AXIS   = "Axis of the joint must not be zero!";
static const char* ERR_PROTECTED    = "The output block is protected!";


//== options ==================================================================

typedef int (*SET_PATH_FUNC)(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg);

// Reports the name of the option which was not accepted.
static int Bad_Option(RXIFRM *frm, REBCNT word) {
	RXA_WORD(frm, 1) = word;
	RXA_TYPE(frm, 1) = RXT_SET_WORD;
	RETURN_ERROR_ID("script", "invalid-arg", 1);
}

// Reads all options before anything is created, because resolving of a value
// may raise an error, which would not return back here.
// Returns RXR_UNSET (0) when all is fine, else the result of the command.
static int Read_Options(RXIFRM *frm, REBCNT n, B2Option *opts, REBCNT *count) {
	REBSER *blk;
	REBCNT  index, tail, type, num = 0;
	RXIARG  key;

	*count = 0;
	if (RXA_TYPE(frm, n) != RXT_BLOCK) return 0;
	blk   = RXA_SERIES(frm, n);
	index = RXA_INDEX(frm, n);
	tail  = SERIES_TAIL(blk);

	while (index < tail) {
		B2Option *opt = &opts[num];
		if (num >= MAX_OPTIONS) RETURN_BAD_ARGS(ERR_OPTIONS);
		type = RL_GET_VALUE(blk, index++, &key);
		if (type != RXT_SET_WORD && type != RXT_WORD) {
			RXA_ARG(frm, 1)  = key;
			RXA_TYPE(frm, 1) = type;
			RETURN_ERROR_ID("script", "invalid-arg", 1);
		}
		opt->word = key.int32a;
		opt->used = FALSE;
		opt->type = RL_GET_VALUE_RESOLVED(blk, index++, &opt->arg);
		if (opt->type == RXT_END) return Bad_Option(frm, opt->word);
		num++;
	}
	*count = num;
	return 0;
}

// Finds an option by its index in the `arg` words and marks it as used.
// The last one is taken when there are more of them.
static B2Option* Use_Option(B2Option *opts, REBCNT count, REBCNT word) {
	B2Option *found = NULL;
	REBCNT n;
	for (n = 0; n < count; n++) {
		if (RL_FIND_WORD(Box2d_arg_words, opts[n].word) != word) continue;
		opts[n].used = TRUE;
		found = &opts[n];
	}
	return found;
}

// Sets fields of the new object by its remaining options and returns its
// handle. The object is destroyed when any of them is not accepted.
static int Finish(RXIFRM *frm, REBHOB *hob, B2Option *opts, REBCNT count, SET_PATH_FUNC set) {
	REBCNT n;
	for (n = 0; n < count; n++) {
		if (opts[n].used) continue;
		if (PE_OK != set(hob, opts[n].word, &opts[n].type, &opts[n].arg)) {
			RL_FREE_HANDLE_CONTEXT(hob);
			return Bad_Option(frm, opts[n].word);
		}
	}
	RETURN_HANDLE(hob);
}

// Reads an option used for creating of the object.
#define USE_OPTION(name, test) \
	if ((opt = Use_Option(opts, count, W_BOX2D_ARG_##name)) && !(test)) return Bad_Option(frm, opt->word)
#define OPT_VEC2(v)   B2_get_vec2(opt->type, &opt->arg, &(v))
#define OPT_FLOAT(f)  B2_get_float(opt->type, &opt->arg, &(f))
#define OPT_LOGIC(b)  (opt->type == RXT_LOGIC && ((b) = opt->arg.int32a != 0, TRUE))
#define OPT_BITS(i)   (opt->type == RXT_INTEGER && ((i) = opt->arg.uint64, TRUE))
#define OPT_INT(i)    (opt->type == RXT_INTEGER && opt->arg.int64 >= MIN_I32 && opt->arg.int64 <= MAX_I32 && ((i) = (int)opt->arg.int64, TRUE))


//== points ===================================================================

// Returns allocated array with points of the argument, or NULL.
static b2Vec2* Read_Points(RXIFRM *frm, REBCNT n, int *count) {
	b2Vec2 *points;
	REBSER *ser;
	REBCNT  index, tail, num, i;

	*count = 0;
	if (RXA_TYPE(frm, n) == RXT_VECTOR) {
		REBCNT info = RXA_VECTOR_INFO(frm, n);
		ser   = RXA_VECTOR_SERIES(frm, n);
		index = RXA_VECTOR_INDEX(frm, n);
		tail  = SERIES_TAIL(ser);
		if (index >= tail || ((tail - index) & 1)) return NULL;
		if (RXI_VECTOR_TYPE(info) != VTSF32 && RXI_VECTOR_TYPE(info) != VTSF64) return NULL;
		num    = (tail - index) / 2;
		points = malloc(num * sizeof(b2Vec2));
		if (!points) return NULL;
		for (i = 0; i < num; i++, index += 2) {
			if (RXI_VECTOR_TYPE(info) == VTSF32) {
				points[i].x = ((float*)SERIES_DATA(ser))[index];
				points[i].y = ((float*)SERIES_DATA(ser))[index + 1];
			} else {
				points[i].x = (float)((double*)SERIES_DATA(ser))[index];
				points[i].y = (float)((double*)SERIES_DATA(ser))[index + 1];
			}
			if (!b2IsValidVec2(points[i])) { free(points); return NULL; }
		}
	}
	else {
		RXIARG arg;
		REBCNT type;
		ser   = RXA_SERIES(frm, n);
		index = RXA_INDEX(frm, n);
		tail  = SERIES_TAIL(ser);
		if (index >= tail) return NULL;
		// Not resolved: an unset word would raise an error and leak the array.
		num    = tail - index;
		points = malloc(num * sizeof(b2Vec2));
		if (!points) return NULL;
		for (i = 0; i < num; i++) {
			type = RL_GET_VALUE(ser, index + i, &arg);
			if (!B2_get_vec2(type, &arg, &points[i])) { free(points); return NULL; }
		}
	}
	*count = (int)num;
	return points;
}

// Points must be farther from each other than Box2D's tolerance.
static REBOOL Are_Close(b2Vec2 a, b2Vec2 b) {
	return b2DistanceSquared(a, b) <= B2_LINEAR_SLOP * B2_LINEAR_SLOP;
}


//== world ====================================================================

COMMAND cmd_box2d_version(RXIFRM *frm, void *ctx) {
	b2Version version = b2GetVersion();
	RXA_TUPLE(frm, 1)[0] = (REBYTE)version.major;
	RXA_TUPLE(frm, 1)[1] = (REBYTE)version.minor;
	RXA_TUPLE(frm, 1)[2] = (REBYTE)version.revision;
	RXA_TUPLE_LEN(frm, 1) = 3;
	RXA_TYPE(frm, 1) = RXT_TUPLE;
	return RXR_VALUE;
}

COMMAND cmd_box2d_world(RXIFRM *frm, void *ctx) {
	B2Option   opts[MAX_OPTIONS], *opt;
	b2WorldDef def = b2DefaultWorldDef();
	REBHOB    *hob;
	REBCNT     count;
	int        result = Read_Options(frm, 1, opts, &count);
	if (result) return result;

	USE_OPTION(WORKERS, OPT_INT(def.workerCount) && def.workerCount >= 1 && def.workerCount <= B2_MAX_WORKERS);

	hob = B2Ref_make(Handle_B2World, NULL);
	if (!hob) RETURN_ERROR(ERR_NO_HANDLE);
	def.userData = hob;
	((B2Ref*)HOB_DATA(hob))->world = b2CreateWorld(&def);
	if (!B2Ref_is_live(hob)) RETURN_ERROR(ERR_MAKE_WORLD);

	return Finish(frm, hob, opts, count, B2World_set_path);
}

COMMAND cmd_box2d_step(RXIFRM *frm, void *ctx) {
	float time;
	i64   substeps = RXA_REF(frm, 3) ? RXA_INT64(frm, 4) : 4;

	ASSERT_WORLD(1);
	if (RXA_TYPE(frm, 2) == RXT_TIME) time = (float)(RXA_TIME(frm, 2) * NANO);
	else ASSERT_FLOAT(2, time);
	if (time < 0.0f) RETURN_ERROR_ID("script", "out-of-range", 2);
	if (substeps < 1 || substeps > 1000) RETURN_ERROR_ID("script", "out-of-range", 4);

	b2World_Step(ARG_REF(1)->world, time, (int)substeps);
	return RXR_VALUE;
}


//== body =====================================================================

COMMAND cmd_box2d_body(RXIFRM *frm, void *ctx) {
	B2Option  opts[MAX_OPTIONS], *opt;
	b2BodyDef def = b2DefaultBodyDef();
	REBHOB   *hob, *world;
	REBCNT    count;
	b2Vec2    position;
	float     angle;
	int       result, type;

	ASSERT_WORLD(1);
	world  = RXA_HANDLE_CONTEXT(frm, 1);
	result = Read_Options(frm, 2, opts, &count);
	if (result) return result;

	// These would be more expensive to change when the body exists.
	USE_OPTION(TYPE, B2_get_type_word(opt->type, &opt->arg, W_BOX2D_TYPE_STATIC, W_BOX2D_TYPE_DYNAMIC, &type));
	if (opt) def.type = (b2BodyType)type;
	USE_OPTION(POSITION, OPT_VEC2(position));
	if (opt) def.position = b2ToPos(position);
	USE_OPTION(ANGLE, OPT_FLOAT(angle));
	if (opt) def.rotation = b2MakeRot(angle);

	hob = B2Ref_make(Handle_B2Body, world);
	if (!hob) RETURN_ERROR(ERR_NO_HANDLE);
	def.userData = hob;
	((B2Ref*)HOB_DATA(hob))->body = b2CreateBody(((B2Ref*)HOB_DATA(world))->world, &def);
	if (!B2Ref_is_live(hob)) RETURN_ERROR(ERR_MAKE_BODY);

	return Finish(frm, hob, opts, count, B2Body_set_path);
}


//== shapes ===================================================================

// Creates a shape of the given type; `geometry` points to its Box2D struct.
static int Make_Shape(RXIFRM *frm, REBCNT n, b2ShapeType type, void *geometry) {
	B2Option   opts[MAX_OPTIONS], *opt;
	b2ShapeDef def  = b2DefaultShapeDef();
	REBHOB    *body = RXA_HANDLE_CONTEXT(frm, 1);
	b2BodyId   id   = ((B2Ref*)HOB_DATA(body))->body;
	REBHOB    *hob;
	B2Ref     *ref;
	REBCNT     count;
	int        result = Read_Options(frm, n, opts, &count);
	if (result) return result;

	USE_OPTION(SENSOR, OPT_LOGIC(def.isSensor));
	// Without this the filter would be changed when the contacts could exist.
	USE_OPTION(CATEGORY, OPT_BITS(def.filter.categoryBits));
	USE_OPTION(MASK,     OPT_BITS(def.filter.maskBits));
	USE_OPTION(GROUP,    OPT_INT(def.filter.groupIndex));

	hob = B2Ref_make(Handle_B2Shape, body);
	if (!hob) RETURN_ERROR(ERR_NO_HANDLE);
	ref = (B2Ref*)HOB_DATA(hob);
	def.userData = hob;
	switch (type) {
	case b2_circleShape:  ref->shape = b2CreateCircleShape (id, &def, geometry); break;
	case b2_capsuleShape: ref->shape = b2CreateCapsuleShape(id, &def, geometry); break;
	case b2_segmentShape: ref->shape = b2CreateSegmentShape(id, &def, geometry); break;
	case b2_polygonShape: ref->shape = b2CreatePolygonShape(id, &def, geometry); break;
	default: break;
	}
	if (!B2Ref_is_live(hob)) RETURN_ERROR(ERR_MAKE_SHAPE);

	return Finish(frm, hob, opts, count, B2Shape_set_path);
}

COMMAND cmd_box2d_box(RXIFRM *frm, void *ctx) {
	b2Polygon polygon;
	b2Vec2 size, center = b2Vec2_zero;
	float  angle = 0.0f, radius = 0.0f;

	ASSERT_BODY(1);
	ASSERT_VEC2(2, size);
	if (RXA_REF(frm, 3)) ASSERT_VEC2(4, center);
	if (RXA_REF(frm, 5)) ASSERT_FLOAT(6, angle);
	if (RXA_REF(frm, 7)) ASSERT_FLOAT_P(8, radius);
	if (size.x <= B2_LINEAR_SLOP || size.y <= B2_LINEAR_SLOP) RETURN_BAD_ARGS(ERR_SIZE);

	polygon = b2MakeOffsetRoundedBox(size.x * 0.5f, size.y * 0.5f, center, b2MakeRot(angle), radius);
	return Make_Shape(frm, 10, b2_polygonShape, &polygon);
}

COMMAND cmd_box2d_circle(RXIFRM *frm, void *ctx) {
	b2Circle circle = {0};

	ASSERT_BODY(1);
	ASSERT_FLOAT(2, circle.radius);
	if (RXA_REF(frm, 3)) ASSERT_VEC2(4, circle.center);
	if (circle.radius <= B2_LINEAR_SLOP) RETURN_BAD_ARGS(ERR_SIZE);

	return Make_Shape(frm, 6, b2_circleShape, &circle);
}

COMMAND cmd_box2d_capsule(RXIFRM *frm, void *ctx) {
	b2Capsule capsule;

	ASSERT_BODY(1);
	ASSERT_VEC2(2, capsule.center1);
	ASSERT_VEC2(3, capsule.center2);
	ASSERT_FLOAT(4, capsule.radius);
	if (capsule.radius <= B2_LINEAR_SLOP) RETURN_BAD_ARGS(ERR_SIZE);
	// Box2D would silently make a circle instead.
	if (Are_Close(capsule.center1, capsule.center2)) RETURN_BAD_ARGS(ERR_SEGMENT);

	return Make_Shape(frm, 6, b2_capsuleShape, &capsule);
}

COMMAND cmd_box2d_segment(RXIFRM *frm, void *ctx) {
	b2Segment segment;

	ASSERT_BODY(1);
	ASSERT_VEC2(2, segment.point1);
	ASSERT_VEC2(3, segment.point2);
	if (Are_Close(segment.point1, segment.point2)) RETURN_BAD_ARGS(ERR_SEGMENT);

	return Make_Shape(frm, 5, b2_segmentShape, &segment);
}

COMMAND cmd_box2d_polygon(RXIFRM *frm, void *ctx) {
	b2Polygon polygon;
	b2Hull    hull;
	b2Vec2   *points;
	float     radius = 0.0f;
	int       count;

	ASSERT_BODY(1);
	if (RXA_REF(frm, 3)) ASSERT_FLOAT_P(4, radius);
	points = Read_Points(frm, 2, &count);
	if (!points) RETURN_BAD_ARGS(ERR_POINTS);
	hull.count = 0;
	if (count >= 3 && count <= B2_MAX_POLYGON_VERTICES) hull = b2ComputeHull(points, count);
	free(points);
	if (hull.count < 3) RETURN_BAD_ARGS(ERR_POLYGON);

	polygon = b2MakePolygon(&hull, radius);
	return Make_Shape(frm, 6, b2_polygonShape, &polygon);
}

COMMAND cmd_box2d_chain(RXIFRM *frm, void *ctx) {
	B2Option   opts[MAX_OPTIONS], *opt;
	b2ChainDef def  = b2DefaultChainDef();
	REBOOL     loop = (REBOOL)(RXA_REF(frm, 3) != 0);
	REBHOB    *body, *hob;
	b2Vec2    *points;
	REBCNT     num;
	int        n, count, result;

	ASSERT_BODY(1);
	body   = RXA_HANDLE_CONTEXT(frm, 1);
	result = Read_Options(frm, 5, opts, &num);
	if (result) return result;
	{
		REBCNT count = num; // used by the macro
		USE_OPTION(CATEGORY,      OPT_BITS(def.filter.categoryBits));
		USE_OPTION(MASK,          OPT_BITS(def.filter.maskBits));
		USE_OPTION(GROUP,         OPT_INT(def.filter.groupIndex));
		USE_OPTION(SENSOR_EVENTS, OPT_LOGIC(def.enableSensorEvents));
	}

	points = Read_Points(frm, 2, &count);
	if (!points) RETURN_BAD_ARGS(ERR_POINTS);
	if (count < (loop ? 3 : 2)) {
		free(points);
		RETURN_BAD_ARGS(ERR_CHAIN);
	}
	for (n = loop ? 0 : 1; n < count; n++) {
		if (Are_Close(points[n], points[n ? n - 1 : count - 1])) {
			free(points);
			RETURN_BAD_ARGS(ERR_CHAIN_CLOSE);
		}
	}

	hob = B2Ref_make(Handle_B2Chain, body);
	if (!hob) {
		free(points);
		RETURN_ERROR(ERR_NO_HANDLE);
	}
	def.userData   = hob;
	def.points     = points;
	def.pointCount = count;
	def.isLoop     = loop;
	// The ends of an open chain continue straight.
	def.ghost1 = b2Sub(b2MulSV(2.0f, points[0]), points[1]);
	def.ghost2 = b2Sub(b2MulSV(2.0f, points[count - 1]), points[count - 2]);
	((B2Ref*)HOB_DATA(hob))->chain = b2CreateChain(((B2Ref*)HOB_DATA(body))->body, &def);
	free(points);
	if (!B2Ref_is_live(hob)) RETURN_ERROR(ERR_MAKE_CHAIN);

	return Finish(frm, hob, opts, num, B2Chain_set_path);
}


//== joint ====================================================================

COMMAND cmd_box2d_joint(RXIFRM *frm, void *ctx) {
	B2Option   opts[MAX_OPTIONS], *opt;
	REBCNT     count;
	REBHOB    *hob, *world;
	B2Ref     *a, *b, *ref;
	b2JointDef base;
	b2Vec2     anchorA, anchorB, axis = {1.0f, 0.0f};
	b2Rot      rotation;
	bool       collide = false;
	float      length;
	int        result, type;

	if (!B2_get_type_word(RXA_TYPE(frm, 1), &RXA_ARG(frm, 1), W_BOX2D_TYPE_DISTANCE, W_BOX2D_TYPE_WHEEL, &type))
		RETURN_ERROR_ID("script", "invalid-arg", 1);
	type += W_BOX2D_TYPE_DISTANCE;
	ASSERT_BODY(2);
	ASSERT_BODY(3);
	a = ARG_REF(2);
	b = ARG_REF(3);
	if (a == b || a->body.world0 != b->body.world0) RETURN_BAD_ARGS(ERR_JOINT_BODIES);
	world  = (REBHOB*)b2World_GetUserData(a->world);
	result = Read_Options(frm, 4, opts, &count);
	if (result) return result;

	anchorB = b2ToVec2(b2Body_GetPosition(b->body));
	anchorA = (type == W_BOX2D_TYPE_DISTANCE) ? b2ToVec2(b2Body_GetPosition(a->body)) : anchorB;
	USE_OPTION(ANCHOR, OPT_VEC2(anchorB));
	if (opt) anchorA = anchorB;
	USE_OPTION(ANCHOR_A, OPT_VEC2(anchorA));
	USE_OPTION(ANCHOR_B, OPT_VEC2(anchorB));
	USE_OPTION(COLLIDE, OPT_LOGIC(collide));
	USE_OPTION(AXIS, OPT_VEC2(axis));
	if (opt && b2Length(axis) < 0.0001f) RETURN_BAD_ARGS(ERR_JOINT_AXIS);
	length = b2MaxFloat(b2Distance(anchorA, anchorB), B2_LINEAR_SLOP);

	hob = B2Ref_make(Handle_B2Joint, world);
	if (!hob) RETURN_ERROR(ERR_NO_HANDLE);
	ref = (B2Ref*)HOB_DATA(hob);

	// The local frames have the same rotation in the world, so the current
	// relative rotation of the bodies is the zero one for the joint.
	rotation = b2MakeRotFromUnitVector(b2Normalize(axis));

#define MAKE_JOINT(Name, ...) do { \
		b2##Name##JointDef def = b2Default##Name##JointDef(); \
		base = def.base; \
		base.userData = hob; \
		base.bodyIdA = a->body; \
		base.bodyIdB = b->body; \
		base.localFrameA.p = b2Body_GetLocalPoint(a->body, b2ToPos(anchorA)); \
		base.localFrameB.p = b2Body_GetLocalPoint(b->body, b2ToPos(anchorB)); \
		base.localFrameA.q = b2InvMulRot(b2Body_GetRotation(a->body), rotation); \
		base.localFrameB.q = b2InvMulRot(b2Body_GetRotation(b->body), rotation); \
		base.collideConnected = collide; \
		def.base = base; \
		__VA_ARGS__; \
		ref->joint = b2Create##Name##Joint(a->world, &def); \
	} while (0)

	switch (type) {
	case W_BOX2D_TYPE_DISTANCE:  MAKE_JOINT(Distance, def.length = length); break;
	case W_BOX2D_TYPE_FILTER:    MAKE_JOINT(Filter, (void)0);    break;
	case W_BOX2D_TYPE_MOTOR:     MAKE_JOINT(Motor, (void)0);     break;
	case W_BOX2D_TYPE_PRISMATIC: MAKE_JOINT(Prismatic, (void)0); break;
	case W_BOX2D_TYPE_REVOLUTE:  MAKE_JOINT(Revolute, (void)0);  break;
	case W_BOX2D_TYPE_WELD:      MAKE_JOINT(Weld, (void)0);      break;
	case W_BOX2D_TYPE_WHEEL:     MAKE_JOINT(Wheel, (void)0);     break;
	}
	if (!B2Ref_is_live(hob)) RETURN_ERROR(ERR_MAKE_JOINT);

	return Finish(frm, hob, opts, count, B2Joint_set_path);
}


//== output blocks ============================================================

static void Add_Vec2(REBSER *blk, b2Vec2 v) {
	RXIARG arg = {0};
	arg.pair.x = v.x;
	arg.pair.y = v.y;
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_PAIR);
}
static void Add_Float(REBSER *blk, float f) {
	RXIARG arg = {0};
	arg.dec64 = f;
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_DECIMAL);
}
static void Add_Logic(REBSER *blk, bool b) {
	RXIARG arg = {0};
	arg.int32a = b ? 1 : 0;
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_LOGIC);
}

// The block for the result: the one given with /into, emptied, or a new one.
// NULL when the given one cannot be modified.
static REBSER* Output_Block(RXIFRM *frm, REBCNT n, REBCNT size) {
	REBSER *blk;
	if (!RXA_REF(frm, n)) return RL_MAKE_BLOCK(size);
	blk = RXA_SERIES(frm, n + 1);
	if (SERIES_GET_FLAG(blk, SER_PROT | SER_LOCK | SER_SIZEP | SER_INT)) return NULL;
	SERIES_TAIL(blk) = 0;
	BLK_TERM(blk);
	return blk;
}


//== events ===================================================================

COMMAND cmd_box2d_events(RXIFRM *frm, void *ctx) {
	b2WorldId id;
	REBSER   *blk;
	REBCNT    type;
	int       n;

	ASSERT_WORLD(1);
	id   = ARG_REF(1)->world;
	type = RL_FIND_WORD(Box2d_event_words, RXA_WORD(frm, 2));
	if (!type) RETURN_ERROR_ID("script", "invalid-arg", 2);
	blk = Output_Block(frm, 3, 16);
	if (!blk) RETURN_BAD_ARGS(ERR_PROTECTED);

	switch (type) {
	case W_BOX2D_EVENT_BEGIN:
	case W_BOX2D_EVENT_END:
	case W_BOX2D_EVENT_HIT: {
		b2ContactEvents events = b2World_GetContactEvents(id);
		if (type == W_BOX2D_EVENT_BEGIN) {
			for (n = 0; n < events.beginCount; n++) {
				B2Ref_append(blk, B2Ref_of_shape(events.beginEvents[n].shapeIdA));
				B2Ref_append(blk, B2Ref_of_shape(events.beginEvents[n].shapeIdB));
			}
		}
		else if (type == W_BOX2D_EVENT_END) {
			for (n = 0; n < events.endCount; n++) {
				B2Ref_append(blk, B2Ref_of_shape(events.endEvents[n].shapeIdA));
				B2Ref_append(blk, B2Ref_of_shape(events.endEvents[n].shapeIdB));
			}
		}
		else {
			for (n = 0; n < events.hitCount; n++) {
				B2Ref_append(blk, B2Ref_of_shape(events.hitEvents[n].shapeIdA));
				B2Ref_append(blk, B2Ref_of_shape(events.hitEvents[n].shapeIdB));
				Add_Vec2(blk, b2ToVec2(events.hitEvents[n].point));
				Add_Vec2(blk, events.hitEvents[n].normal);
				Add_Float(blk, events.hitEvents[n].approachSpeed);
			}
		}
		break;
	}
	case W_BOX2D_EVENT_SENSOR_BEGIN:
	case W_BOX2D_EVENT_SENSOR_END: {
		b2SensorEvents events = b2World_GetSensorEvents(id);
		if (type == W_BOX2D_EVENT_SENSOR_BEGIN) {
			for (n = 0; n < events.beginCount; n++) {
				B2Ref_append(blk, B2Ref_of_shape(events.beginEvents[n].sensorShapeId));
				B2Ref_append(blk, B2Ref_of_shape(events.beginEvents[n].visitorShapeId));
			}
		}
		else {
			for (n = 0; n < events.endCount; n++) {
				B2Ref_append(blk, B2Ref_of_shape(events.endEvents[n].sensorShapeId));
				B2Ref_append(blk, B2Ref_of_shape(events.endEvents[n].visitorShapeId));
			}
		}
		break;
	}
	case W_BOX2D_EVENT_MOVE: {
		b2BodyEvents events = b2World_GetBodyEvents(id);
		for (n = 0; n < events.moveCount; n++) {
			b2BodyMoveEvent *event = &events.moveEvents[n];
			// The body could be destroyed after the step.
			if (!b2Body_IsValid(event->bodyId)) continue;
			B2Ref_append(blk, (REBHOB*)event->userData);
			Add_Vec2(blk, b2ToVec2(event->transform.p));
			Add_Float(blk, b2Rot_GetAngle(event->transform.q));
			Add_Logic(blk, event->fellAsleep);
		}
		break;
	}
	case W_BOX2D_EVENT_JOINT: {
		b2JointEvents events = b2World_GetJointEvents(id);
		for (n = 0; n < events.count; n++) {
			if (!b2Joint_IsValid(events.jointEvents[n].jointId)) continue;
			B2Ref_append(blk, (REBHOB*)events.jointEvents[n].userData);
		}
		break;
	}
	}
	RETURN_BLOCK(blk);
}


//== forces ===================================================================

COMMAND cmd_box2d_apply_force(RXIFRM *frm, void *ctx) {
	b2Vec2 force, point;
	ASSERT_BODY(1);
	ASSERT_VEC2(2, force);
	if (RXA_REF(frm, 3)) {
		ASSERT_VEC2(4, point);
		b2Body_ApplyForce(ARG_REF(1)->body, force, b2ToPos(point), true);
	}
	else b2Body_ApplyForceToCenter(ARG_REF(1)->body, force, true);
	return RXR_VALUE;
}

COMMAND cmd_box2d_apply_torque(RXIFRM *frm, void *ctx) {
	float torque;
	ASSERT_BODY(1);
	ASSERT_FLOAT(2, torque);
	b2Body_ApplyTorque(ARG_REF(1)->body, torque, true);
	return RXR_VALUE;
}

COMMAND cmd_box2d_apply_impulse(RXIFRM *frm, void *ctx) {
	b2Vec2 impulse, point;
	ASSERT_BODY(1);
	ASSERT_VEC2(2, impulse);
	if (RXA_REF(frm, 3)) {
		ASSERT_VEC2(4, point);
		b2Body_ApplyLinearImpulse(ARG_REF(1)->body, impulse, b2ToPos(point), true);
	}
	else b2Body_ApplyLinearImpulseToCenter(ARG_REF(1)->body, impulse, true);
	return RXR_VALUE;
}

COMMAND cmd_box2d_apply_spin(RXIFRM *frm, void *ctx) {
	float impulse;
	ASSERT_BODY(1);
	ASSERT_FLOAT(2, impulse);
	b2Body_ApplyAngularImpulse(ARG_REF(1)->body, impulse, true);
	return RXR_VALUE;
}

COMMAND cmd_box2d_explode(RXIFRM *frm, void *ctx) {
	b2ExplosionDef def = b2DefaultExplosionDef();
	b2Vec2 position;
	ASSERT_WORLD(1);
	ASSERT_VEC2(2, position);
	ASSERT_FLOAT_P(3, def.radius);
	ASSERT_FLOAT(4, def.impulsePerLength);
	if (RXA_REF(frm, 5)) ASSERT_FLOAT_P(6, def.falloff);
	if (RXA_REF(frm, 7)) def.maskBits = RXA_UINT64(frm, 8);
	def.position = b2ToPos(position);
	b2World_Explode(ARG_REF(1)->world, &def);
	return RXR_VALUE;
}


//== queries ==================================================================

typedef struct {
	b2ShapeId shape;
	b2Vec2    point;
	b2Vec2    normal;
	float     fraction;
} RayHit;

typedef struct {
	RayHit *hits;
	int     count;
	int     size;
	REBOOL  failed;
} RayHits;

static float On_Ray_Hit(b2ShapeId shape, b2Pos point, b2Vec2 normal, float fraction, void *context) {
	RayHits *ray = (RayHits*)context;
	RayHit  *hit;
	if (ray->count == ray->size) {
		int     size = ray->size ? 2 * ray->size : 16;
		RayHit *hits = realloc(ray->hits, size * sizeof(RayHit));
		if (!hits) {
			ray->failed = TRUE;
			return 0.0f; // stop
		}
		ray->hits = hits;
		ray->size = size;
	}
	hit = &ray->hits[ray->count++];
	hit->shape    = shape;
	hit->point    = b2ToVec2(point);
	hit->normal   = normal;
	hit->fraction = fraction;
	return 1.0f; // continue
}

static int Compare_Hits(const void *a, const void *b) {
	float fa = ((const RayHit*)a)->fraction;
	float fb = ((const RayHit*)b)->fraction;
	return (fa > fb) - (fa < fb);
}

static void Add_Hit(REBSER *blk, b2ShapeId shape, b2Vec2 point, b2Vec2 normal, float fraction) {
	B2Ref_append(blk, B2Ref_of_shape(shape));
	Add_Vec2(blk, point);
	Add_Vec2(blk, normal);
	Add_Float(blk, fraction);
}

COMMAND cmd_box2d_cast_ray(RXIFRM *frm, void *ctx) {
	b2QueryFilter filter = b2DefaultQueryFilter();
	b2WorldId     world;
	b2Vec2        from, to;
	REBSER       *blk;

	ASSERT_WORLD(1);
	ASSERT_VEC2(2, from);
	ASSERT_VEC2(3, to);
	world = ARG_REF(1)->world;
	to    = b2Sub(to, from);
	if (!b2IsValidVec2(to)) RETURN_ERROR_ID("script", "invalid-arg", 3);
	if (RXA_REF(frm, 5)) filter.maskBits = RXA_UINT64(frm, 6);

	if (RXA_REF(frm, 4)) {
		RayHits ray = {0};
		int n;
		b2World_CastRay(world, b2ToPos(from), to, filter, On_Ray_Hit, &ray);
		if (ray.failed) {
			free(ray.hits);
			RETURN_ERROR(ERR_NO_MEMORY);
		}
		blk = RL_MAKE_BLOCK(4 * ray.count);
		if (ray.count) {
			qsort(ray.hits, ray.count, sizeof(RayHit), Compare_Hits);
			for (n = 0; n < ray.count; n++)
				Add_Hit(blk, ray.hits[n].shape, ray.hits[n].point, ray.hits[n].normal, ray.hits[n].fraction);
		}
		free(ray.hits);
	}
	else {
		b2RayResult hit = b2World_CastRayClosest(world, b2ToPos(from), to, filter);
		if (!hit.hit) return RXR_NONE;
		blk = RL_MAKE_BLOCK(4);
		Add_Hit(blk, hit.shapeId, b2ToVec2(hit.point), hit.normal, hit.fraction);
	}
	RETURN_BLOCK(blk);
}

typedef struct {
	REBSER *blk;
	REBOOL  exact;   // only shapes which contain the point
	b2Pos   point;
} Overlaps;

static bool On_Overlap(b2ShapeId shape, void *context) {
	Overlaps *over = (Overlaps*)context;
	REBHOB   *hob;
	RXIARG    arg;
	REBCNT    n;

	if (over->exact && !b2Shape_TestPoint(shape, over->point)) return true;
	hob = B2Ref_of_shape(shape);
	if (hob && hob->sym == Handle_B2Chain) {
		// More segments of the same chain may be found.
		for (n = 0; n < SERIES_TAIL(over->blk); n++) {
			RL_GET_VALUE(over->blk, n, &arg);
			if (arg.handle.hob == hob) return true;
		}
	}
	B2Ref_append(over->blk, hob);
	return true;
}

COMMAND cmd_box2d_overlap(RXIFRM *frm, void *ctx) {
	b2QueryFilter filter = b2DefaultQueryFilter();
	Overlaps over = {0};
	b2Vec2   from, to;
	b2AABB   box;

	ASSERT_WORLD(1);
	ASSERT_VEC2(2, from);
	ASSERT_VEC2(3, to);
	if (RXA_REF(frm, 4)) filter.maskBits = RXA_UINT64(frm, 5);
	box.lowerBound = b2Min(from, to);
	box.upperBound = b2Max(from, to);
	over.blk = RL_MAKE_BLOCK(8);
	b2World_OverlapAABB(ARG_REF(1)->world, b2Pos_zero, box, filter, On_Overlap, &over);
	RETURN_BLOCK(over.blk);
}

COMMAND cmd_box2d_shapes_at(RXIFRM *frm, void *ctx) {
	b2QueryFilter filter = b2DefaultQueryFilter();
	Overlaps over = {0};
	b2Vec2   point;
	b2AABB   box;

	ASSERT_WORLD(1);
	ASSERT_VEC2(2, point);
	if (RXA_REF(frm, 3)) filter.maskBits = RXA_UINT64(frm, 4);
	box.lowerBound = box.upperBound = point;
	over.exact = TRUE;
	over.point = b2ToPos(point);
	over.blk   = RL_MAKE_BLOCK(4);
	b2World_OverlapAABB(ARG_REF(1)->world, b2Pos_zero, box, filter, On_Overlap, &over);
	RETURN_BLOCK(over.blk);
}

COMMAND cmd_box2d_local_point(RXIFRM *frm, void *ctx) {
	b2Vec2 point;
	ASSERT_BODY(1);
	ASSERT_VEC2(2, point);
	point = b2Body_GetLocalPoint(ARG_REF(1)->body, b2ToPos(point));
	RXA_PAIR(frm, 1).x = point.x;
	RXA_PAIR(frm, 1).y = point.y;
	RXA_TYPE(frm, 1) = RXT_PAIR;
	return RXR_VALUE;
}

COMMAND cmd_box2d_world_point(RXIFRM *frm, void *ctx) {
	b2Vec2 point;
	ASSERT_BODY(1);
	ASSERT_VEC2(2, point);
	point = b2ToVec2(b2Body_GetWorldPoint(ARG_REF(1)->body, point));
	RXA_PAIR(frm, 1).x = point.x;
	RXA_PAIR(frm, 1).y = point.y;
	RXA_TYPE(frm, 1) = RXT_PAIR;
	return RXR_VALUE;
}


//== draw =====================================================================
//
// Box2D's debug draw translated to the draw dialect. Only commands which are
// the same in the Blend2D and the AGG extension are used. Rounded shapes are
// made as polygons, so no change of the line width is needed.

#define ARC_STEPS 8   // segments per half circle

typedef struct {
	REBSER    *blk;
	b2HexColor fill;    // the last used colors
	b2HexColor pen;
} Painter;

// Indexes of the words given to `init-draw`.
enum {
	DRAW_FILL,
	DRAW_PEN,
	DRAW_POLYGON,
	DRAW_CIRCLE,
	DRAW_LINE,
	DRAW_POINT,
	DRAW_MAX
};

// Bound words. Their context is kept alive by the module (see `draw-words`).
static REBVAL Draw_Words[DRAW_MAX];

COMMAND cmd_box2d_init_draw(RXIFRM *frm, void *ctx) {
	REBSER *words = RXA_SERIES(frm, 1);
	REBCNT  n;
	if (SERIES_TAIL(words) != DRAW_MAX) return RXR_FALSE;
	for (n = 0; n < DRAW_MAX; n++) Draw_Words[n] = *BLK_SKIP(words, n);
	return RXR_TRUE;
}

#define NO_COLOR ((b2HexColor)-1)

static void Add_Word(REBSER *blk, REBCNT index) {
	RXIARG arg = {0};
	// Makes the room, because only the core can expand the block.
	if (RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_NONE) > 0)
		*BLK_LAST(blk) = Draw_Words[index];
}

static void Add_Color(REBSER *blk, b2HexColor color, REBYTE alpha) {
	RXIARG arg = {0};
	arg.tuple_len = 4;
	arg.tuple_bytes[0] = (REBYTE)(color >> 16);
	arg.tuple_bytes[1] = (REBYTE)(color >> 8);
	arg.tuple_bytes[2] = (REBYTE)color;
	arg.tuple_bytes[3] = alpha;
	RL_SET_VALUE(blk, SERIES_TAIL(blk), arg, RXT_TUPLE);
}

static void Use_Pen(Painter *p, b2HexColor color) {
	if (p->pen == color) return;
	p->pen = color;
	Add_Word(p->blk, DRAW_PEN);
	Add_Color(p->blk, color, 255);
}

static void Use_Fill(Painter *p, b2HexColor color) {
	if (p->fill == color) return;
	p->fill = color;
	Add_Word(p->blk, DRAW_FILL);
	Add_Color(p->blk, color, 128);
}

// Appends points of an arc from the normal n1 to the normal n2.
static void Add_Arc(REBSER *blk, b2Vec2 center, float radius, b2Vec2 n1, b2Vec2 n2) {
	float angle = atan2f(b2Cross(n1, n2), b2Dot(n1, n2));
	int   n, steps;
	if (angle < 0.0f) angle += 2.0f * B2_PI;
	steps = MAX(1, (int)ceilf(angle * ARC_STEPS / B2_PI - 0.001f));
	for (n = 0; n <= steps; n++)
		Add_Vec2(blk, b2MulAdd(center, radius, b2RotateVector(b2MakeRot(angle * n / steps), n1)));
}

static void Draw_Polygon(b2WorldTransform transform, const b2Vec2 *vertices, int count, float radius, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	b2Vec2   points[B2_MAX_POLYGON_VERTICES];
	int      n;

	Use_Fill(p, color);
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_POLYGON);
	for (n = 0; n < count; n++) {
		points[n] = b2ToVec2(b2TransformWorldPoint(transform, vertices[n]));
		if (radius <= 0.0f) Add_Vec2(p->blk, points[n]);
	}
	if (radius <= 0.0f) return;
	for (n = 0; n < count; n++) {
		b2Vec2 prev = points[n ? n - 1 : count - 1];
		b2Vec2 next = points[n + 1 < count ? n + 1 : 0];
		b2Vec2 n1   = b2RightPerp(b2Normalize(b2Sub(points[n], prev)));
		b2Vec2 n2   = b2RightPerp(b2Normalize(b2Sub(next, points[n])));
		Add_Arc(p->blk, points[n], radius, n1, n2);
	}
}

static void Draw_Capsule(b2Pos p1, b2Pos p2, float radius, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	b2Vec2   a = b2ToVec2(p1), b = b2ToVec2(p2);
	b2Vec2   n = b2RightPerp(b2Normalize(b2Sub(b, a)));

	Use_Fill(p, color);
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_POLYGON);
	Add_Arc(p->blk, b, radius, n, b2Neg(n));
	Add_Arc(p->blk, a, radius, b2Neg(n), n);
}

static void Draw_Line(b2Pos p1, b2Pos p2, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_LINE);
	Add_Vec2(p->blk, b2ToVec2(p1));
	Add_Vec2(p->blk, b2ToVec2(p2));
}

static void Draw_Solid_Circle(b2WorldTransform transform, b2Vec2 center, float radius, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	b2Pos    c = b2TransformWorldPoint(transform, center);

	Use_Fill(p, color);
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_CIRCLE);
	Add_Vec2(p->blk, b2ToVec2(c));
	Add_Float(p->blk, radius);
	// shows the rotation
	Draw_Line(c, b2OffsetPos(c, b2MulSV(radius, b2Rot_GetXAxis(transform.q))), color, context);
}

static void Draw_Circle(b2Pos center, float radius, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	Use_Fill(p, color);
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_CIRCLE);
	Add_Vec2(p->blk, b2ToVec2(center));
	Add_Float(p->blk, radius);
}

static void Draw_Point(b2Pos point, float size, b2HexColor color, void *context) {
	Painter *p = (Painter*)context;
	Use_Fill(p, color);
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_POINT);
	Add_Vec2(p->blk, b2ToVec2(point));
}

static void Draw_Bounds(b2AABB box, b2HexColor color, void *context) {
	// A box would be filled too, so it is made of lines.
	Painter *p = (Painter*)context;
	b2Vec2   a = box.lowerBound, b = box.upperBound;
	Use_Pen(p, color);
	Add_Word(p->blk, DRAW_LINE);
	Add_Vec2(p->blk, a);
	Add_Vec2(p->blk, (b2Vec2){b.x, a.y});
	Add_Vec2(p->blk, b);
	Add_Vec2(p->blk, (b2Vec2){a.x, b.y});
	Add_Vec2(p->blk, a);
}

COMMAND cmd_box2d_draw(RXIFRM *frm, void *ctx) {
	b2DebugDraw draw = b2DefaultDebugDraw();
	Painter     painter;

	ASSERT_WORLD(1);

	if (RXA_REF(frm, 2)) {
		REBSER *what  = RXA_SERIES(frm, 3);
		REBCNT  index = RXA_INDEX(frm, 3);
		RXIARG  arg;
		REBCNT  type;
		draw.drawShapes = false;
		while ((type = RL_GET_VALUE(what, index++, &arg))) {
			REBCNT word = (type == RXT_WORD) ? RL_FIND_WORD(Box2d_show_words, arg.int32a) : 0;
			switch (word) {
			case W_BOX2D_SHOW_SHAPES:   draw.drawShapes   = true; break;
			case W_BOX2D_SHOW_JOINTS:   draw.drawJoints   = true; break;
			case W_BOX2D_SHOW_BOUNDS:   draw.drawBounds   = true; break;
			case W_BOX2D_SHOW_CONTACTS: draw.drawContacts = true; break;
			case W_BOX2D_SHOW_NORMALS:  draw.drawContacts = draw.drawContactNormals = true; break;
			case W_BOX2D_SHOW_FORCES:   draw.drawContacts = draw.drawContactForces  = true; break;
			default:
				RXA_ARG(frm, 1)  = arg;
				RXA_TYPE(frm, 1) = type;
				RETURN_ERROR_ID("script", "invalid-arg", 1);
			}
		}
	}
	else draw.drawJoints = true;

	painter.blk = Output_Block(frm, 4, 256);
	if (!painter.blk) RETURN_BAD_ARGS(ERR_PROTECTED);
	painter.fill = painter.pen = NO_COLOR;

	draw.DrawSolidPolygonFcn = Draw_Polygon;
	draw.DrawCircleFcn       = Draw_Circle;
	draw.DrawSolidCircleFcn  = Draw_Solid_Circle;
	draw.DrawSolidCapsuleFcn = Draw_Capsule;
	draw.DrawLineFcn         = Draw_Line;
	draw.DrawPointFcn        = Draw_Point;
	draw.DrawBoundsFcn       = Draw_Bounds;
	draw.context             = &painter;
	b2World_Draw(ARG_REF(1)->world, &draw);

	RETURN_BLOCK(painter.blk);
}
