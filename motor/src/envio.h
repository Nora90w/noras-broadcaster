// Envío propio por RTMP y RTMPS, con retraso. libobs solo entrega lo comprimido.
#pragma once
#include "motor.h"

/// Hay lo necesario para usarlo. Si no, se transmite con el envío de OBS.
bool sender_available();
/// Registra la salida «nora_envio». `folder`: dónde guardar lo que no cabe en la RAM.
void register_sender(const Str &folder);
/// Lo que avisa la señal «nora_envio».
enum class Sending { live = 1, lost, ended };
/// Deja de enviar en el momento y descarta lo que falta.
void sender_cut(obs_output_t *o);
void sender_stats(obs_data_t *out);
