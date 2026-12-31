#pragma once
// Note les méthodes compilées par le JIT dans jit.txt (host/jitnote.c), à partir du démarrage de Mono.
void jitnote_start (void);
// Ajoute au fichier celles vues depuis le dernier appel.
void jitnote_save (void);
