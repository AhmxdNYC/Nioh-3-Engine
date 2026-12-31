// bossrush_weather.h - "Random weather" for a run of bosses (RandomWeather in the mod's section of its ini, set on the Mod Combos page): the Weather mod's service "weather" shows a
// random weather for each fight of a run (rule-4 combo). The rules: bossrush_weather_calc.h.
// The mod's .cpp says whether the player has the combo on, RushWeatherIsOn: N3ComboIsOn with the names of its Combo= line as text.
// The run touches no sky value and no setting of the Weather mod. Worker only.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_driver.h).
bool RushWeatherIsOn(uint64_t now);
#ifdef BR_ONE_BOSS
const brush::Run* OneRun();  // one_boss.h: a fight of One boss, nullptr = none
#else
const brush::Run* OneRun() { return nullptr; }
#endif
const N3WeatherSvc* g_weather = nullptr;
brush::WeatherRun g_rushWeather;
// the combo is on: in general, and its own switch, which starts off. The ini is read again twice a second.
bool RushWeatherCombo() {
    static uint64_t next;
    static bool want;
    RushLoad();  // carries an older setting over
    if (Ms() >= next) { next = Ms() + 500; want = IniInt(BR_SEC, L"RandomWeather", 0) != 0; }
    return want && RushWeatherIsOn(Ms());
}
// the weather of this fight for the log; nullptr = none shown
const char* RushWeatherNow() { return g_rushWeather.shown && g_weather && g_weather->name ? g_weather->name(g_rushWeather.last) : nullptr; }
void RushWeatherTick(uint64_t now) {
    static N3ComboSlot slot;
    static brush::WeatherMissing missing;
    brush::WeatherRun& w = g_rushWeather;
    const bool combo = RushWeatherCombo(), on = On() && combo;
    // asked for only while the player wants it. Once found it stays: switched off in a fight, the weather still has to go back
    if (on && !g_weather && (g_weather = static_cast<const N3WeatherSvc*>(N3SlotBind(&slot, g_core, N3_WEATHER_SVC, 1, now))) != nullptr)
        Log(BR_LOG ": service '%s' v%u found", N3_WEATHER_SVC, g_weather->hdr.version);
    if (brush::WeatherTellMissing(missing, on, g_weather != nullptr, now)) Log(BR_LOG ": no '%s' service (Weather mod missing or off: no random weather)", N3_WEATHER_SVC);
    if (!w.rng) w.rng = (uint32_t)now * 2654435761u | 1u;
    const brush::Run* one = g_rush.Active() ? nullptr : OneRun();
    const brush::Run& run = one ? *one : g_rush;
    if (on && one) {  // it is on: he stands in its place, and a load ends it
        N3World pos;
        N3WorldRead(&pos);
        w.away = false;
        brush::WeatherArena(w, run, false, pos.loading != 0, pos.player != 0, true, now);
    } else if (on && g_rush.Active()) {
        N3World pos;
        N3WorldRead(&pos);
        const bool trip = g_rushTrip.on || RushTripBusy(), inArena = g_rushInArena.load() == 1;
        w.away = brush::WeatherAway(w.away, pos.loading != 0, inArena, trip || g_rush.phase == brush::kStarting);
        brush::WeatherArena(w, g_rush, trip, pos.loading != 0, pos.player != 0, inArena, now);
    } else {
        w.away = w.loading = w.standing = false;
    }
    switch (brush::WeatherStep(w, g_weather, on, run, now)) {
        case brush::kWeatherSet: Log(BR_LOG ": weather of fight %d/%d, set in the arena: %s", run.cur + 1, run.Total(), RushWeatherNow() ? RushWeatherNow() : "?"); break;
        case brush::kWeatherRefused: Log(BR_LOG ": no random weather (%s)", brush::WeatherWhy(g_weather) ? brush::WeatherWhy(g_weather) : "another mod has the weather"); break;
        case brush::kWeatherBack: Log(BR_LOG ": the weather is the player's own again"); break;
        case brush::kWeatherLoad: Log(BR_LOG ": the game loads: the weather is set in the arena after it"); break;
        default: break;
    }
}
