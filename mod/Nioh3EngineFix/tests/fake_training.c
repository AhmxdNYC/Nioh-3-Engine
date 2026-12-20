/* fake_training.c - stand-in Nioh3Training.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). It exports the
   Style Meter key functions Training has, so the test can prove they no longer decide where Style Meter's settings are (2.0.28). */
__declspec(dllexport) int Nioh3Training_StyleSet(int what, int v) { (void)what; return v; }
__declspec(dllexport) int Nioh3Training_StyleGet(int what) { (void)what; return 0; }
__declspec(dllexport) int Nioh3Training_StyleKeys(void) { return 27; }
