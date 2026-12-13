# The Baroque Consort plugin wrapper: what Logic sees (an AU MIDI effect, type aumi), the controls and the panel.
# The notes and the player live in ../engine.
#
# The identifiers below were chosen once, for the first build, and must never change (Logic finds saved projects'
# plugins by them). Declared as a MIDI effect the same way as Continuo, which works in Logic on both Macs.

juce_add_plugin(BaroqueConsort
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.baroqueconsort
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 BqCn
    FORMATS                     AU VST3
    PRODUCT_NAME                "BaroqueConsort"
    PLUGIN_NAME                 "Baroque Consort"
    DESCRIPTION                 "A Baroque consort: Purcell's Cold Song, or music it composes as it plays (MIDI effect)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(BaroqueConsort PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(BaroqueConsort PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(BaroqueConsort
    PRIVATE
        baroque_engine
        BaroqueConsortFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
