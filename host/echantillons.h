// Profil par échantillons, sur la machine de dev seulement (qemu-arm ou natif).
// PKPROBE_SAMPLE=<fichier> : toutes les 2 ms de CPU, note où en est le thread
// principal (temps, pc, lr). tools/echantillons.py en fait un classement.
#pragma once

void echantillons_start (const char *path, double origine);
