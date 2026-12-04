juce_add_plugin(LyricalPlugin
    PRODUCT_NAME "Lyrical"
    COMPANY_NAME "Lyrical"
    BUNDLE_ID "com.lyrical.synth"
    PLUGIN_MANUFACTURER_CODE Lyrl
    PLUGIN_CODE Lyr8
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Lyrical can process an external audio input through its delay and distortion.")

target_sources(LyricalPlugin PRIVATE
    Parameters.cpp
    PluginProcessor.cpp
    PluginEditor.cpp
    Widgets.cpp)

target_compile_definitions(LyricalPlugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LyricalPlugin
    PRIVATE
        lyrical_dsp
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
