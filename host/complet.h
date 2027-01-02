#pragma once
#include <stddef.h>

// Les fichiers de l'app sont-ils tous là, et de la même version que l'eboot ?
// Rend 1 si oui. Sinon, 0 et l'explication pour le joueur dans « message ».
int complet_verifier (const char *liste, const char *dossier, char *message, size_t taille);

#ifdef __vita__
// Montre le message, attend un bouton (60 s au plus).
void complet_montrer (const char *message);
#endif
