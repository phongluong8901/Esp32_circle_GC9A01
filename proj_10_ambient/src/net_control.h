#pragma once
#include "app_state.h"

void setupWebServer();
void setupBle();

void setWifiMode(WifiModeType mode);
void setBleEnabled(bool en);
void notifyBleState();

void handleNetworkLoop();
