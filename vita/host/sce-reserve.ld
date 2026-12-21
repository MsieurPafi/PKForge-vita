/*
 * Inséré dans le script de lien de VitaSDK (INSERT AFTER), pour réserver de la
 * place aux données SCE que vita-elf-create ajoute à la fin du segment de code
 * (tables d'import et d'export, quelques Ko). Les données (segment RW) sont
 * alignées sur 64 Ko après le code : sans marge, l'écart dépend de la taille du
 * code, et sous ~3 Ko la conversion échoue (« Cannot allocate … for SCE data at
 * end of segment 0 », run 11). On avance le compteur de 16 Ko après le dernier
 * élément du code : l'écart est toujours d'au moins 16 Ko. Ne dépend pas de
 * __sce_headroom, que tous les scripts de VitaSDK ne connaissent pas.
 */
SECTIONS
{
  . = . + 0x4000;
}
INSERT AFTER .eh_frame;
