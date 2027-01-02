// Une installation faite en deux temps (le .vpk, puis un dossier à copier) peut être
// incomplète, ou mélanger deux versions. Sans ce contrôle, l'app se fermait sans un mot.
//
// tools/build-release.sh met dans le .vpk la liste de ce qui doit se trouver dans le dossier
// de l'app (fichiers.txt) :
//   première ligne : la version, aussi dans version.txt du dossier ;
//   ensuite        : « <taille> <chemin> », « - » pour une taille libre, et « ? » devant le
//                    chemin d'un fichier facultatif (cris, images du parc), « ! » devant
//                    un fichier que le joueur va chercher lui-même (pilote, PUBLIC=1).
// La liste entière n'est regardée qu'au premier lancement d'une version : plus de 200 fichiers
// se comptent en secondes sur la carte mémoire. installe.txt garde la dernière version vue
// complète. Un .vpk de développement n'a pas de liste : on ne regarde que l'indispensable.
#include "complet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define NOMMES 4

static int
lire_ligne (FILE *f, char *ligne, size_t taille)
{
	if (!fgets (ligne, (int) taille, f))
		return 0;
	ligne[strcspn (ligne, "\r\n")] = 0;
	return 1;
}

// La première ligne d'un fichier du dossier, vide s'il manque.
static void
premiere_ligne (const char *dossier, const char *nom, char *ligne, size_t taille)
{
	char chemin[512];
	snprintf (chemin, sizeof (chemin), "%s/%s", dossier, nom);
	ligne[0] = 0;
	FILE *f = fopen (chemin, "r");
	if (!f)
		return;
	if (!lire_ligne (f, ligne, taille))
		ligne[0] = 0;
	fclose (f);
}

// 0 : absent ; -1 : pas la bonne taille ; 1 : bon.
static int
etat (const char *dossier, const char *nom, const char *taille)
{
	char chemin[512];
	struct stat st;
	snprintf (chemin, sizeof (chemin), "%s/%s", dossier, nom);
	if (stat (chemin, &st) != 0)
		return 0;
	return taille[0] == '-' || (long long) st.st_size == atoll (taille) ? 1 : -1;
}

int
complet_verifier (const char *liste, const char *dossier, char *message, size_t taille)
{
	static const char *indispensables[] = { "app.txt", "lib/System.Private.CoreLib.dll" };
	char version[128] = "", vue[128], ligne[512], noms[1024] = "";
	int mauvais = 0, pilote = 0;

	for (size_t i = 0; i < sizeof (indispensables) / sizeof (*indispensables); i++)
		if (etat (dossier, indispensables[i], "-") != 1) {
			snprintf (message, taille,
				"PKForge's files are missing.\n\n"
				"Copy the \"pkprobe\" folder of the download\n"
				"to ux0:data/, then start PKForge again.\n\n"
				"Not found: %s/%s", dossier, indispensables[i]);
			return 0;
		}

	FILE *f = fopen (liste, "r");
	if (!f)
		return 1;
	if (!lire_ligne (f, version, sizeof (version)) || !version[0]) {
		fclose (f);
		return 1;
	}
	premiere_ligne (dossier, "version.txt", vue, sizeof (vue));
	if (strcmp (vue, version) != 0) {
		fclose (f);
		snprintf (message, taille,
			"The app and its files are not the same version.\n\n"
			"Install the .vpk and copy the \"pkprobe\" folder\n"
			"from the same download. Your saves are not affected.\n\n"
			"App: %s\nFiles: %s", version, vue[0] ? vue : "unknown");
		return 0;
	}
	premiere_ligne (dossier, "installe.txt", vue, sizeof (vue));
	if (strcmp (vue, version) == 0) {
		fclose (f);
		return 1;
	}
	while (lire_ligne (f, ligne, sizeof (ligne))) {
		char *nom = strchr (ligne, ' ');
		if (!nom)
			continue;
		*nom++ = 0;
		int facultatif = nom[0] == '?', a_chercher = nom[0] == '!';
		nom += facultatif + a_chercher;
		int e = etat (dossier, nom, ligne);
		if (e == 1 || (e == 0 && facultatif))
			continue;
		if (a_chercher) {
			pilote++;
			continue;
		}
		if (mauvais++ < NOMMES) {
			size_t n = strlen (noms);
			snprintf (noms + n, sizeof (noms) - n, "\n%s (%s)", nom, e == 0 ? "missing" : "damaged or incomplete");
		}
	}
	fclose (f);
	if (mauvais) {
		size_t n = strlen (noms);
		if (mauvais > NOMMES)
			snprintf (noms + n, sizeof (noms) - n, "\nand %d more", mauvais - NOMMES);
		snprintf (message, taille,
			"Some of PKForge's files were not copied correctly.\n\n"
			"Copy the \"pkprobe\" folder to ux0:data/ again.\n"
			"Your saves are not affected.\n%s", noms);
		return 0;
	}
	if (pilote) {
		snprintf (message, taille,
			"One step left: the graphics driver.\n\n"
			"PKForge cannot include it. Download PSVita_Release.zip\n"
			"(version 3.9) from github.com/GrapheneCt/PVR_PSP2\n"
			"and copy its .suprx files to\n%s/module/", dossier);
		return 0;
	}
	snprintf (ligne, sizeof (ligne), "%s/installe.txt", dossier);
	f = fopen (ligne, "w");
	if (f) {
		fprintf (f, "%s\n", version);
		fclose (f);
	}
	return 1;
}

#ifdef __vita__
#include <psp2/ctrl.h>
#include <psp2/kernel/threadmgr.h>
#include <vita2d.h>

void
complet_montrer (const char *message)
{
	SceCtrlData pad;
	// Avant le pilote de PKForge et avant Mono : vita2d et la police du système suffisent.
	vita2d_init ();
	vita2d_set_clear_color (RGBA8 (24, 40, 72, 255));
	vita2d_pgf *police = vita2d_load_default_pgf ();
	sceCtrlSetSamplingMode (SCE_CTRL_MODE_DIGITAL);
	int lache = 0;
	for (int i = 0; i < 60 * 60; i++) { // vita2d attend l'écran : 60 images par seconde
		vita2d_start_drawing ();
		vita2d_clear_screen ();
		if (police) {
			vita2d_pgf_draw_text (police, 60, 80, RGBA8 (244, 200, 74, 255), 1.5f, "PKForge");
			vita2d_pgf_draw_text (police, 60, 140, RGBA8 (255, 255, 255, 255), 1.1f, message);
			vita2d_pgf_draw_text (police, 60, 510, RGBA8 (156, 180, 216, 255), 1.0f, "Press any button to close.");
		}
		vita2d_end_drawing ();
		vita2d_swap_buffers ();
		memset (&pad, 0, sizeof (pad));
		sceCtrlPeekBufferPositive (0, &pad, 1);
		// Le bouton qui a lancé l'app peut être encore tenu.
		if (!pad.buttons)
			lache = 1;
		else if (lache)
			break;
	}
}
#endif
