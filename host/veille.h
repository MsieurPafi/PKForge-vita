#pragma once
// Surveille le fil de l'écran (run 60 : app figée sans aucune trace).
void veille_demarrer (void); // à appeler depuis le fil à surveiller
void veille_pouls (void);    // à chaque tour de la boucle de l'écran
int veille_est_ecran (void); // l'appelant est le fil surveillé
void veille_arreter (void);  // le fil a fini son travail
