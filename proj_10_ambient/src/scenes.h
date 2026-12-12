#pragma once
#include <Arduino.h>

void initScenes();
void spawnRipple(float x, float y);

void renderKoiPond(float t, unsigned long now);
void renderFireplace(float t);
void renderLavaLamp(float t);
void renderRadioCtrl();
void renderQrConnect();
