#pragma once
// Préparation des méthodes AOT avant leur premier appel (D47) : voir chauffe.c.

// Avant d'exécuter du code managé. `cle` change avec le code AOT : une liste d'un autre build ne sert pas.
void chauffe_open (const char *cle);
// Lance le fil de préparation (une fois). Le premier écran est affiché.
void chauffe_start (void);
// Ajoute à la liste ce que ce lancement a appris, dans un fil à part.
void chauffe_save (int attendre);
