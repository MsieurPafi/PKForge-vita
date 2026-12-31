// Sons (D45) : host/son.c sans changement, plus les fonctions que hote.cpp publie.
#include "../../../host/son.c"
int32_t
pkh_sound_open (const uint16_t *chemin, int32_t n)
{
	MonoString s = { chemin, n };
	return icall_sound_open (&s);
}
int32_t pkh_sound_play (int32_t son, int32_t marche) { return icall_sound_play (son, marche); }
void pkh_sound_volume (int32_t son, float volume) { icall_sound_volume (son, volume); }
int32_t pkh_sound_state (int32_t son) { return icall_sound_state (son); }
int32_t pkh_sound_position (int32_t son) { return icall_sound_position (son); }
void pkh_sound_seek (int32_t son, int32_t ms) { icall_sound_seek (son, ms); }
void pkh_sound_close (int32_t son) { icall_sound_close (son); }
