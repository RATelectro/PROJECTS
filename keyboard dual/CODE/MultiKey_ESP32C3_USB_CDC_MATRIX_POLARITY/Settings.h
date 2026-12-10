<<<<<<< SEARCH
inline LedGlobalSettings defaultLedGlobalSettings() {
    LedGlobalSettings s = {};
    s.enabled = 1;
    s.brightness = Config::DEFAULT_BRIGHTNESS;
    s.effect = LED_STATIC;
    s.effectSpeed = 128;
    s.keypressAnimation = KEYPRESS_PULSE;
    s.keypressSpeed = 128;
    s.sleepAnimation = SLEEP_BREATHE;
    s.sleepSpeed = 128;
    s.sleepTimeoutMs = Config::DEFAULT_SLEEP_TIMEOUT_MS;
    s.bleIndicators = 1;
    s.mixMode = MIX_ADD_NORM;
    s.colorR = 0; s.colorG = 20; s.colorB = 0;
    s.prevLayerColorR = 255; s.prevLayerColorG = 255; s.prevLayerColorB = 255;
    s.layerFlashFadeMs = 300;
};
    s.backlightBrightness = 0;
    s.backlightR = 0; s.backlightG = 60; s.backlightB = 40;
    s.layerFlashEnabled = 1;
    s.nextLayerColorR = 0; s.nextLayerColorG = 160; s.nextLayerColorB = 0;
    s.prevLayerColorR = 160; s.prevLayerColorG = 60; s.prevLayerColorB = 0;
    s.layerFlashFadeMs = 700;
    return s;
}
=======
inline LedGlobalSettings defaultLedGlobalSettings() {
    LedGlobalSettings s = {};
    s.enabled = 1;
    s.brightness = Config::DEFAULT_BRIGHTNESS;
    s.effect = LED_STATIC;
    s.effectSpeed = 128;
    s.keypressAnimation = KEYPRESS_PULSE;
    s.keypressSpeed = 128;
    s.sleepAnimation = SLEEP_BREATHE;
    s.sleepSpeed = 128;
    s.sleepTimeoutMs = Config::DEFAULT_SLEEP_TIMEOUT_MS;
    s.bleIndicators = 1;
    s.mixMode = MIX_ADD_NORM;
    s.colorR = 0; s.colorG = 20; s.colorB = 0;
    s.prevLayerColorR = 255; s.prevLayerColorG = 255; s.prevLayerColorB = 255;
    s.layerFlashFadeMs = 300;
    return s;
}
>>>>>>> REPLACE
