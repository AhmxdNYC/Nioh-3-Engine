// rl_shop.h - Roguelike: between two rooms the Amrita of the run buys something (rl_shop_calc.h: what, and the price). A row under the doors opens it; after a purchase
// the doors are back. The kit takes the price and hands over what was bought in one go on the game's thread; when that fails the price is given back and nothing changed.
// No row when the game's way of paying was not found, and none before the first room is won. Included by rl_driver.h.
#pragma once

RlPurse RlPurseNow() { AcquireSRWLockShared(&g_rlEyeLock); RlPurse p = g_rlPurse; ReleaseSRWLockShared(&g_rlEyeLock); if (GetTickCount64() - p.at > 2000) p.ok = false; return p; }
void RlToDoors() { RlChoice(rl::kDoors); RlSet(kRlDoors); }
void RlShopSee() {  // while the doors are up: the row comes as soon as the purse is known
    RlRun& g = g_rl; const RlPurse p = RlPurseNow();
    if (!p.ok || g.r.room < 1) { if (g.choice > rl::kDoors) { g.choice = rl::kDoors; g_pkPad.n = rl::kDoors; if (g_pkPad.sel >= rl::kDoors) g_pkPad.sel = 0; } return; }
    if (p.at > g.shopAt) rl::ShopSee(g.shop, g.r.room, p.have + g.shop.spent);  // not with what he had before the last purchase
    if (g.choice == rl::kDoors) { g.choice = rl::kDoors + 1; g_pkPad.n = rl::kDoors + 1; }  // the picture is up already: it only gets a row more
}
bool RlShopFace(int i, n3run::PickFace* f) {
    const RlRun& g = g_rl;
    if (g.state == kRlShop) { const RlPurse p = RlPurseNow(); *f = rl::ShopFace(g.r, g.shop, i, p.ok ? p.have : 0, p.room); return true; }
    if (g.state != kRlDoors || i < rl::kDoors) return false;
    *f = rl::ShopRow(g.r, RlPurseNow().have); return true;
}
void RlShopLine(char* out, int cap) {
    char t[32]; rl::AmritaText(RlPurseNow().have, t, sizeof t);
    snprintf(out, (size_t)cap, "You have %s Amrita from this run. Prices rise with each purchase in an act.%s", t, g_rl.cls == rl::kMine ? " Your own Amrita is never spent." : "");
}
void RlShopOpen() { RlChoice(rl::ShopThings(g_rl.r).n + 1, true); RlSet(kRlShop); }  // a hasty A goes back
void RlShopTick(uint64_t now, const char* next) {
    RlRun& g = g_rl; static rl::Orders o; static rl::Run before; static int thing;
    if (g.price) {  // paid for: the kit is at work
        if (!RcCanPress()) PkHide();
        if (g.kitStep == 0) { if (!RlKitTick(&o, false)) return; }
        else if (!RlKitTick(nullptr, false)) return;
        char t[32]; rl::AmritaText(g.price, t, sizeof t);
        if (g_rlJob.paid) { rl::ShopBought(g.shop, g.price); g.shopAt = GetTickCount64(); AcquireSRWLockExclusive(&g_rlEyeLock); if (g_rlPurse.at <= g.shopAt) g_rlPurse.have = g_rlPurse.have > g.price ? g_rlPurse.have - g.price : 0; ReleaseSRWLockExclusive(&g_rlEyeLock);
            Log(RL_OWNER ": bought thing %d for %s Amrita, %d in this act", thing, t, g.shop.bought); ToastF(cGreen, 4000, "Bought for %s Amrita", t); }
        else { g.r = before; g.was = before; RlCards(); RlFxSet(g.r, false); Log(RL_OWNER ": thing %d was not bought: nothing is paid", thing); ToastF(cOrange, 4000, "That did not work. You keep your Amrita."); }
        g.price = 0;
        RlToDoors();
        return;
    }
    const int t = RlChoose(now, "Spend Amrita", next, [&](int i) { n3run::PickFace f; RlShopFace(i, &f); return f; }, [&](int, char* out, int cap) { RlShopLine(out, cap); }, true);
    if (t < 0) return;
    const rl::ShopList l = rl::ShopThings(g.r); const RlPurse p = RlPurseNow();
    if (t >= l.n) { RlToDoors(); return; }
    const bool freeRoll = l.thing[t] == rl::kShDoors && g.r.freeRerolls > 0;
    const int may = freeRoll ? (int)rl::kShOk : p.ok ? rl::ShopMay(g.shop, l.thing[t], p.have, p.room) : (int)rl::kShPoor;
    if (may) { ToastF(cOrange, 2500, "%s", may == rl::kShFull ? "You carry as many elixirs as you can" : "You have too little Amrita for that"); const int at = g_pkPad.sel; RlChoice(l.n + 1); g_pkPad.sel = at; return; }
    thing = l.thing[t]; before = g.r; g.was = g.r;
    if (freeRoll) {
        rl::ShopTake(g.r, thing, o);
        ToastF(cGreen, 3500, "Free reroll used (%d left)", g.r.freeRerolls);
        RlToDoors();
        return;
    }
    g.price = g.pay = rl::ShopPrice(g.shop, thing);
    rl::ShopTake(g.r, thing, o);
    g.kitStep = 0;
    RlKitTick(&o, false);
}
