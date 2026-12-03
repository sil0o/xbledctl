#ifndef I18N_H
#define I18N_H

enum AppLanguage {
    LANG_EN = 0,
    LANG_FR = 1,
    LANG_COUNT = 2
};

enum StatusMsgId {
    MSG_PLUG_USB = 0,
    MSG_SEARCHING,
    MSG_DETECTED_APPLYING,
    MSG_APPLYING,
    MSG_READY,
    MSG_CONNECTED_APPLIED,
    MSG_SOME_APPLIED,
    MSG_COULD_NOT_APPLY,
    MSG_NO_CTRL_SELECTED,
    MSG_CTRL_UNAVAILABLE,
    MSG_CTRL_DISCONNECTED,
    MSG_LED_OFF,
    MSG_LED_SET,
    MSG_FAILED_UPDATE,
    MSG_CTRL_SELECTED,
    MSG_SFX_REACTIVE_ON,
    MSG_MUSIC_REACTIVE_ON
};

struct LangStrings {
    const char *connected;
    const char *disconnected;
    const char *section_controller;
    const char *no_controller;
    const char *controller_n;
    const char *refresh;
    const char *section_brightness;
    const char *section_led_mode;
    const char *reactive_sfx;
    const char *reactive_sfx_tip;
    const char *reactive_music;
    const char *reactive_music_tip;
    const char *trigger_input_label;
    const char *trigger_inputs[8];
    const char *sensitivity;
    const char *modes[8];
    const char *start_with_windows;
    const char *minimize_to_tray;
    const char *themes[3];
    const char *theme_tooltip_fmt;
    const wchar_t *tray_open;
    const wchar_t *tray_quit;

    /* Status messages */
    const char *msg_plug_usb;
    const char *msg_searching;
    const char *msg_detected_applying;
    const char *msg_applying;
    const char *msg_ready;
    const char *msg_connected_applied;
    const char *msg_some_applied;
    const char *msg_could_not_apply;
    const char *msg_no_ctrl_selected;
    const char *msg_ctrl_unavailable;
    const char *msg_ctrl_disconnected;
    const char *msg_led_off;
    const char *msg_led_set_fmt;
    const char *msg_failed_update;
    const char *msg_ctrl_selected;
    const char *msg_sfx_reactive_fmt;
    const char *msg_music_reactive_fmt;
};

static const char *LANGUAGE_NAMES[LANG_COUNT] = {
    "English",
    "Fran\xc3\xa7" "ais"
};

static inline const LangStrings *GetLangStrings(int lang)
{
    static const LangStrings EN = {
        "CONNECTED",
        "DISCONNECTED",
        "CONTROLLER",
        "No controller detected",
        "Xbox Controller %d",
        "Refresh",
        "BRIGHTNESS",
        "LED MODE",
        "Trigger / Button",
        "Flashes when your chosen trigger/button is pressed AND a loud sound occurs (ignores reloads & wind)",
        "Music (Bass)",
        "Pulses to bass & kick drums, capped at your brightness",
        "Input",
        {
            "Right Trigger (RT)",
            "Left Trigger (LT)",
            "Right Bumper (RB)",
            "Left Bumper (LB)",
            "A Button",
            "B Button",
            "X Button",
            "Y Button"
        },
        "Sensitivity",
        {
            "Off",
            "Steady",
            "Fast Blink",
            "Slow Blink",
            "Charging",
            "Fade Slow",
            "Fade Fast",
            "Fade In"
        },
        "Start with Windows",
        "Minimize to tray",
        { "Auto", "Dark", "Light" },
        "Theme: %s (click to switch)",
        L"Open Xbox LED Control",
        L"Quit",
        "Plug in your controller with a USB cable",
        "Searching for controller...",
        "Controller detected - applying settings...",
        "Applying settings...",
        "Ready - adjust brightness or pick a mode",
        "Controller connected - settings applied",
        "Some controllers applied - try Refresh",
        "Could not apply settings - try Refresh",
        "No controller selected - click Refresh",
        "Selected controller unavailable - choose another",
        "Controller disconnected - plug in via USB",
        "LED turned off",
        "LED set to %s (%d%%)",
        "Failed to update LED - try Refresh",
        "Controller selected",
        "Trigger / Button active (max %d%%)",
        "Music (Bass) active (max %d%%)"
    };

    static const LangStrings FR = {
        "CONNECT\xc3\x89" "E",
        "D\xc3\x89" "CONNECT\xc3\x89" "E",
        "MANETTE",
        "Aucune manette d\xc3\xa9" "tect\xc3\xa9" "e",
        "Manette Xbox %d",
        "Actualiser",
        "LUMINOSIT\xc3\x89",
        "MODE LED",
        "G\xc3\xa2" "chette / Bouton",
        "Clignote quand la touche choisie est appuy\xc3\xa9" "e ET qu'un son fort retentit (ignore rechargement & vent)",
        "Musique (Basses)",
        "Pulse au rythme des basses et percussions, limit\xc3\xa9" " par la luminosit\xc3\xa9",
        "Touche",
        {
            "G\xc3\xa2" "chette droite (RT)",
            "G\xc3\xa2" "chette gauche (LT)",
            "Bumper droit (RB)",
            "Bumper gauche (LB)",
            "Bouton A",
            "Bouton B",
            "Bouton X",
            "Bouton Y"
        },
        "Sensibilit\xc3\xa9",
        {
            "\xc3\x89" "teint",
            "Fixe",
            "Clign. rapide",
            "Clign. lent",
            "En charge",
            "Fondu lent",
            "Fondu rapide",
            "Apparition"
        },
        "D\xc3\xa9" "marrer avec Windows",
        "R\xc3\xa9" "duire dans la barre",
        { "Auto", "Sombre", "Clair" },
        "Th\xc3\xa8" "me : %s (cliquer pour changer)",
        L"Ouvrir Xbox LED Control",
        L"Quitter",
        "Branchez votre manette avec un c\xc3\xa2" "ble USB",
        "Recherche de la manette...",
        "Manette d\xc3\xa9" "tect\xc3\xa9" "e - application...",
        "Application des r\xc3\xa9" "glages...",
        "Pr\xc3\xaa" "t - ajustez la luminosit\xc3\xa9" " ou le mode",
        "Manette connect\xc3\xa9" "e - r\xc3\xa9" "glages appliqu\xc3\xa9" "s",
        "Certaines manettes appliqu\xc3\xa9" "es - actualisez",
        "\xc3\x89" "chec de l'application - actualisez",
        "Aucune manette s\xc3\xa9" "lectionn\xc3\xa9" "e - actualisez",
        "Manette indisponible - choisissez-en une autre",
        "Manette d\xc3\xa9" "connect\xc3\xa9" "e - branchez-la en USB",
        "LED \xc3\xa9" "teinte",
        "LED : %s (%d%%)",
        "\xc3\x89" "chec de mise \xc3\xa0" " jour - actualisez",
        "Manette s\xc3\xa9" "lectionn\xc3\xa9" "e",
        "G\xc3\xa2" "chette / Bouton actif (max %d%%)",
        "Musique (Basses) actif (max %d%%)"
    };

    if (lang == LANG_FR)
        return &FR;
    return &EN;
}

#endif /* I18N_H */
