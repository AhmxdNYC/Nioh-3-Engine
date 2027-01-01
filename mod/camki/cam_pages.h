// cam_pages.h - CamKi's Camera Customization page ("page.CamKi", cam_pages.cpp).
#pragma once

struct Nioh3CoreApi;
// Call once from Nioh3Mod_Init. active: 0 while the camera hooks still wait (Linux / Proton). Returns 1 when published (Core v4);
// 0 = no Core v4 (the mod menu then shows no Camera tab).
bool CamZoomToggle(bool woke);  // the shortcut: the saved distance off / on, woke = on (cammenu::Zoom); false = the ini could not be written. Then LoadCamIni
int CamPagesPublish(const Nioh3CoreApi* api, int (*active)(void));
