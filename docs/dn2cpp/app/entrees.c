// Boutons, tactile et clavier : host/entrees.c sans changement, plus les fonctions que hote.cpp publie.
#include "../../../host/entrees.c"
int32_t pkh_input_next (int32_t *out) { return icall_input_next (out); }
int32_t
pkh_keyboard_open (const uint16_t *texte, int32_t n, int32_t nombre, int32_t lignes, int32_t max)
{
	MonoString s = { texte, n };
	return icall_keyboard_open (&s, nombre, lignes, max);
}
int32_t pkh_keyboard_poll (void) { return icall_keyboard_poll (); }
const uint16_t *pkh_keyboard_text (void) { return icall_keyboard_text ()->chars; }
void pkh_keyboard_close (void) { icall_keyboard_close (); }
