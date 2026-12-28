// The natives ViceGaragePics calls: their lines from ViceHook's natives.h (MIT; names from its NativeDB, CC BY 4.0), on our own caller.
// Made by a script; add a native by copying its line.
#pragma once
#include "nat.h"

namespace CAM {
	static inline Vector3 GET_FINAL_RENDERED_CAM_COORD() { return nat::invoke<Vector3>(0x13D4BE90ACAD1FDAull); }
	static inline float GET_FINAL_RENDERED_CAM_FOV() { return nat::invoke<float>(0xE1AF7095FB508868ull); }
	static inline Vector3 GET_FINAL_RENDERED_CAM_ROT(int p0) { return nat::invoke<Vector3>(0x7A22D9359FD97A42ull, p0); }
	static inline BOOL IS_CINEMATIC_CAM_RENDERING() { return nat::invoke<BOOL>(0xCE552407408387F8ull); }
	static inline BOOL IS_CINEMATIC_IDLE_CAM_RENDERING() { return nat::invoke<BOOL>(0xE140157F368C1995ull); }
	static inline BOOL IS_SCREEN_FADED_IN() { return nat::invoke<BOOL>(0x0430B50DC8065BD9ull); }
}
namespace DLC {
	static inline BOOL GET_IS_LOADING_SCREEN_ACTIVE() { return nat::invoke<BOOL>(0x6F9A64F38E2B40A7ull); }
}
namespace ENTITY {
	static inline void DELETE_ENTITY(Any p0) { nat::invoke<void>(0x42E65B68B32C7387ull, p0); }
	static inline BOOL DOES_ENTITY_EXIST(Entity p0) { return nat::invoke<BOOL>(0xD1F0E9882BD42914ull, p0); }
	static inline void FREEZE_ENTITY_POSITION(Entity p0, BOOL p1) { nat::invoke<void>(0x294E68AB82610485ull, p0, p1); }
	static inline Vector3 GET_ENTITY_COORDS(Entity p0, BOOL p1) { return nat::invoke<Vector3>(0x6C660BB25792A0F9ull, p0, p1); }
	static inline float GET_ENTITY_HEIGHT_ABOVE_GROUND(Entity p0, BOOL p1) { return nat::invoke<float>(0x5F709C16F2C4A451ull, p0, p1); }
	static inline float GET_ENTITY_SPEED(Entity p0) { return nat::invoke<float>(0x5ACC207E04945AEFull, p0); }
	static inline void SET_ENTITY_AS_MISSION_ENTITY(Entity p0, BOOL p1, BOOL p2) { nat::invoke<void>(0xF7D1A79123E63D77ull, p0, p1, p2); }
	static inline void SET_ENTITY_COLLISION(Entity p0, BOOL p1, BOOL p2, BOOL p3) { nat::invoke<void>(0xF6BAC47309907DF6ull, p0, p1, p2, p3); }
	static inline void SET_ENTITY_COORDS_NO_OFFSET(Entity p0, Vector3 p1, BOOL p2, BOOL p3, BOOL p4, float p5) { nat::invoke<void>(0x53E25C7ADC65CCAEull, p0, p1, p2, p3, p4, p5); }
	static inline void SET_ENTITY_HEADING(Entity p0, float p1) { nat::invoke<void>(0xBA3B9AE430D463F9ull, p0, p1); }
	static inline void SET_ENTITY_ROTATION(Entity p0, Vector3 p1, int p2, BOOL p3) { nat::invoke<void>(0x0121BBE16337CEB2ull, p0, p1, p2, p3); }
	static inline void SET_ENTITY_VISIBLE(Entity p0, BOOL p1) { nat::invoke<void>(0x37B27ED0E86B4B03ull, p0, p1); }
}
namespace INTERIOR {
	static inline int GET_INTERIOR_FROM_ENTITY(Entity p0) { return nat::invoke<int>(0xA89B909E4BE89767ull, p0); }
}
namespace PED {
	static inline BOOL IS_PED_SITTING_IN_ANY_VEHICLE(Entity p0) { return nat::invoke<BOOL>(0x124601077D955A79ull, p0); }
}
namespace PLAYER {
	static inline Entity PLAYER_PED_ID() { return nat::invoke<Entity>(0x6471F11FF69D8A77ull); }
}
namespace STREAMING {
	static inline void CLEAR_HD_AREA() { nat::invoke<void>(0xB1AD8D7227C4DDBCull); }
	static inline void SET_HD_AREA(Vector3 p0, float p1) { nat::invoke<void>(0x05CA34B247746FA5ull, p0, p1); }
}
namespace VEHICLE {
	static inline void _RESET_ALL_VEHICLE_DIRT(Entity p0) { nat::invoke<void>(0x64F3F1110638A77Eull, p0); }
	static inline void _SET_INTERIOR_DIRT_LEVEL(Entity p0, float p1) { nat::invoke<void>(0x5575CDEB38C8B5A0ull, p0, p1); }
	static inline void DELETE_VEHICLE(Any p0) { nat::invoke<void>(0x73B58F071DF56F62ull, p0); }
	static inline void REQUEST_VEHICLE_HIGH_DETAIL_MODEL(Entity p0) { nat::invoke<void>(0x742DDCA87B47E108ull, p0); }
	static inline void SET_FORCE_HD_VEHICLE(Entity p0, BOOL p1) { nat::invoke<void>(0xEDCA3A43F7A24C2Bull, p0, p1); }
	static inline void SET_VEHICLE_DIRT_LEVEL(Entity p0, float p1) { nat::invoke<void>(0x116EA2F58A73CB9Full, p0, p1); }
	static inline void SET_VEHICLE_ENGINE_ON(Entity p0, BOOL p1, BOOL p2, BOOL p3) { nat::invoke<void>(0x3465D18749B305EBull, p0, p1, p2, p3); }
	static inline void SET_VEHICLE_HANDBRAKE(Entity p0, BOOL p1) { nat::invoke<void>(0x3B1668EF6E41AE51ull, p0, p1); }
	static inline void SET_VEHICLE_LIGHTS(Entity p0, int p1) { nat::invoke<void>(0x6AD351829D60F5F1ull, p0, p1); }
	static inline void SET_VEHICLE_LOD_MULTIPLIER(Entity p0, float p1) { nat::invoke<void>(0x615133F0A0A1D4E4ull, p0, p1); }
	static inline BOOL SET_VEHICLE_ON_GROUND_PROPERLY(Entity p0, BOOL p1, int p2, BOOL p3) { return nat::invoke<BOOL>(0xFE1F80AD8D9CCCDAull, p0, p1, p2, p3); }
	static inline void SET_VEHICLE_STEER_BIAS(Entity p0, float p1) { nat::invoke<void>(0x1611B03C7B2551EEull, p0, p1); }
}
