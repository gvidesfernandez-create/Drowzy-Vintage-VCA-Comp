# El envoltorio VST3 de JUCE solo entrega el ultimo punto de automatizacion de cada bloque.
# Este parche (propuesto en el foro de JUCE para la 9.0.1) entrega todos los puntos con su posicion.
function(dz_patch file anchor replacement)
  file(READ "${file}" src)
  string(FIND "${src}" "DZ_PATCH" done)
  if(NOT done EQUAL -1)
    return()
  endif()
  string(FIND "${src}" "${anchor}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "Parche de automatizacion: no encuentro '${anchor}' en ${file}. Revisa la version de JUCE.")
  endif()
  string(REPLACE "${anchor}" "${replacement}" src "${src}")
  file(WRITE "${file}" "${src}")
  message(STATUS "Parche aplicado: ${file}")
endfunction()

set(dz_header "${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/processors/juce_AudioProcessorParameter.h")
set(dz_wrapper "${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")

set(dz_old_a "virtual void setValue (float newValue) = 0;")
set(dz_new_a "virtual void setValue (float newValue) = 0;
    virtual void setValueAt (int /*offsetSamples*/, float /*newValue*/) {} // DZ_PATCH")

set(dz_old_b "if (const auto change = getPointFromQueue (paramQueue, numPoints - 1))")
set(dz_new_b [=[if (const auto change = [&] /* DZ_PATCH */
                {
                    if (auto* dzParam = comPluginInstance->getParamForVSTParamID (vstParamID))
                        for (Steinberg::int32 dzPoint = 0; dzPoint < numPoints; ++dzPoint)
                            if (const auto dzChange = getPointFromQueue (paramQueue, dzPoint))
                                dzParam->setValueAt ((int) dzChange->offsetSamples, (float) dzChange->value);

                    return getPointFromQueue (paramQueue, numPoints - 1);
                }())]=])

dz_patch("${dz_header}" "${dz_old_a}" "${dz_new_a}")
dz_patch("${dz_wrapper}" "${dz_old_b}" "${dz_new_b}")
