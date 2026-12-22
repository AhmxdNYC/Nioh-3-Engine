// training_svc.h - Training publishes its "training" service (shared/abi/training_abi.h): Training's side of a Boss Match, for
// Boss Rematch. Once: from the worker's start, else (Core not loaded yet) from the pump (report_ctx_game.h TrSessionCtxTick).
#pragma once
#include "../shared/abi/training_abi.h"
static const N3TrainingSvc g_tr_svc = {N3_SVC_HDR(N3TrainingSvc, N3_TRAINING_SVC_VERSION), TrRosterPending, TrNativePhase,
    TrNativeRosterPending, TrNativeGatePending, TrNativeGateOpened, TrNativeGateMission, TrWavesFight, TrGateFightAgain, Nioh3Training_TrainHere, TrFieldArrive};
static void TrSvcPublish(const Nioh3CoreApi* c) {
    static volatile LONG done;
    if (InterlockedExchange(&done, 1)) return;
    if (!c->svc_publish(N3_TRAINING_SVC, N3_TRAINING_SVC_VERSION, &g_tr_svc, (uint32_t)sizeof g_tr_svc, "Training"))
        Log("service \"%s\" refused (another owner holds the name): Boss Rematch runs as without Training", N3_TRAINING_SVC);
}
