// boss_mode_end.h - the game's own BossBattleModeEnd steps (T-static, any module). Moved from Training's BossModeEnd
// (training/training_boss_mode.h, batch C1b) so the Arena Trip tool ends a native boss mode with Training off ('Leave arena',
// 'Return to where I was'). Every call goes through GrFn (byte patterns on any game version); cm = CharMgr().
#pragma once
static void BossModeEndSteps(uint64_t cm) {
    if (((uint8_t (*)(uint64_t))GrFn(0x1C1AE20))(cm)) ((void (*)(uint64_t))GrFn(0x1C0CFB4))(cm);
    ((void (*)(uint64_t))GrFn(0x1C0CEEC))(cm); ((void (*)(uint64_t))GrFn(0x1C0D068))(cm);
    ((void (*)(uint64_t))GrFn(0x1C0E83C))(cm); ((void (*)(uint64_t))GrFn(0x9DECF8))(cm);
}
