# AM9 MEMC – prototype natif

Base CoreELEC fix3d d03d1bf, Kodi CoreELEC/xbmc 8fcd75758a0a1ef2d7939bfe75c9639c3195e7dc.
Le correctif se construit avec Kodi pour Amlogic-ce. Il ne faut installer aucun ZIP dans Kodi. La version 0.4.1 de l'extension ne fournit aucun composant nécessaire ici.

## Construction

Depuis une branche locale qui suit albaintor/CoreELEC, branche am9-native-memc, attendre la fin de toute compilation en cours. La capture nécessite le pilote et Kodi dans la même image. Pour passer de la version GPU seule à cette version, reconstruire les paquets concernés dans un environnement CoreELEC fonctionnel.

```sh
git pull --ff-only
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
./scripts/clean adla-aml
./scripts/clean kodi
make image
```

Ces commandes mettent à jour une image de la branche qui intègre déjà la capture GE2D et les modèles ADLA. Si le correctif de common_drivers a aussi changé, nettoyer common_drivers et linux avant de reconstruire.

## Décodage expérimental Amlogic

Activer l’accélération amcodec et autoriser la résolution du fichier. Kodi tente le VPU pour les sources éligibles de largeur et hauteur paires. Le pilote amlvideo convertit les surfaces avec GE2D pendant le retrait de l’image sur /dev/video10. Les deux vues MVC sont réunies côte à côte avant la restitution de la surface au décodeur. Par défaut, le chemin conserve une copie du tampon YUV vers Kodi et le transfert des textures GLES. Les images protégées, entrelacées ou encore compressées sont refusées.

### Essai DMA-BUF sur Amlogic-no

La capture DMA-BUF et l’import EGL sont automatiques. Si le pilote refuse l’export, Kodi revient à la copie. Les commandes suivantes sont réservées aux comparaisons de performance.

| Mode | Commande SSH avant ouverture du film |
|---|---|
| Copie classique | `touch /storage/.config/am9-disable-dmabuf` |
| DMA-BUF sans import EGL | `rm -f /storage/.config/am9-disable-dmabuf && touch /storage/.config/am9-dmabuf-no-egl` |
| Rétablir le fonctionnement automatique | `rm -f /storage/.config/am9-disable-dmabuf /storage/.config/am9-dmabuf-no-egl` |

La première image conserve la copie habituelle. Le pilote crée ensuite à la demande jusqu’à douze destinations contiguës sur heap-cached-codecmm. Il conserve le tampon de secours pour les images incompatibles et lorsque toutes les destinations sont occupées. Il ne partage ni les surfaces du décodeur ni les contenus protégés. La fermeture du lecteur libère les références du pilote. Le rendu conserve les descripteurs des textures jusqu’au signal de fin de lecture du GPU, contrôlé à chaque image affichée.

`AM9 VPU DMA-BUF active` compte les images partagées avec Kodi. Comparer ce nombre au compteur GE2D. La ligne `AM9 GLES DMA-BUF` compte les importations de ces images dans les trois textures R8 et les transferts classiques de ces mêmes images. `noSlot` compte les images que le pilote a dû copier, faute de destination libre : chacune coûte une copie complète puis un transfert GLES. Vérifier que `imported` augmente, que `uploaded=0` et que `noSlot` reste stable après le démarrage. Un refus EGL entraîne un repli automatique. Si l’image est incorrecte malgré un import réussi, utiliser le mode sans EGL ou revenir au mode de référence. Les fichiers témoins persistent après redémarrage.

Après les premières importations, `reused` compte les images pour lesquelles les trois noms de textures ont été réutilisés. Les EGLImage sont toujours créées pour chaque nouvelle surface. Si le pilote refuse la réaffectation, `retry=true` indique le retour aux textures neuves pour le reste de la session de rendu.

Pour tester les contours et la stabilité temporelle, sélectionner Ultimate en 2D (ADLA 256 × 128) et créer `touch /storage/.config/am9-hd-temporal` en SSH avant de rouvrir le film. Comparer le même passage sans le fichier (`rm -f /storage/.config/am9-hd-temporal`). Le compteur cumulatif `historyPairs` indique les paires consécutives éligibles, même si les contrôles locaux rejettent le lissage. Les deux yeux ont des historiques séparés. En MVC, vérifier `views=2`, la cadence, les replis Fast et la séparation des vues avant de conclure sur la qualité.

La suppression des copies explicites concerne GE2D → Kodi → textures GLES. Le VPU, la conversion GE2D, les lectures CPU pour ADLA et les sorties interpolées restent nécessaires. Le pilote graphique peut encore effectuer des copies internes. Comparer les moyennes de capture, la cadence et les pertes à réglages identiques.

En lecture, vérifier le journal avec la commande suivante.

```sh
grep -E 'AM9 (VPU|MEMC|GLES|RIFE)' /storage/.kodi/temp/kodi.log | tail -20
```

La ligne AM9 VPU selection donne les dimensions communiquées par le démultiplexeur. Le pilote accepte les tampons alignés sur 16 pixels jusqu’à 1088 lignes. Il retire le remplissage de chaque œil lorsque les dimensions visibles sont plus petites. AM9 GLES ready signale une première soumission. Toutes les cinq secondes, generated/s estime la cadence des sorties du codec par leur numéro de séquence, submitted/s compte les sorties distinctes envoyées au rendu (y compris les répétitions sur coupure) et interpolated/s les images intermédiaires seules. skipped indique les sorties qui n’ont pas atteint cette étape et display la fréquence rapportée par Kodi. Les champs gaps>25ms et maxGap repèrent les irrégularités de soumission. Ces mesures ne garantissent pas la cadence HDMI. Pour une source de 23,976 i/s, viser environ 59,94 soumissions/s (ou 47,952 en mode 2x) et peu d’intervalles supérieurs à 25 ms hors pause, saut et changement de fréquence.

La ligne AM9 VPU GE2D active confirme le transfert d’une image. Pour un MKV MVC 1080p, attendre 3840x1080 et views=2. Pour un SBS ou Top/Bottom déjà assemblé, views=1 décrit la surface décodée unique. La moyenne mesure les appels qui ont retourné une image, y compris GE2D et la copie. Elle exclut le temps passé à attendre les données et le rendu GPU. En cas d’échec, AM9 VPU capture failed annonce une tentative de reprise logicielle avec les derniers paquets conservés. Une coupure est possible jusqu’à la prochaine image clé.

La qualité s’adapte automatiquement pendant la lecture. Le journal signale les réductions de charge par `reduced work` et les changements de profil par `cadence fallback`. Le profil enregistré revient à la prochaine ouverture.

## Essai visuel

Dans Paramètres > Lecteur > Vidéos, choisir indépendamment MEMC 2D et MEMC 3D. Chaque liste propose Off, Fast, Balanced (défaut), Detail et Ultimate (RIFE). Les choix sont conservés à la mise à jour et appliqués à la prochaine lecture. Les sources incompatibles suivent le chemin Kodi normal.

Le réglage **MEMC output frame rate** s’applique à la prochaine lecture. Le mode automatique (valeur 2 par défaut) choisit ×2 en 3D MVC, SBS et TAB, et 59,94/60 en 2D. Les choix explicites 60 (0) et ×2 (1) restent disponibles. La liste blanche et le réglage de changement de fréquence de Kodi sont respectés.

En ×2, Kodi privilégie la sortie progressive correspondante (23,976 → 47,952, 24 → 48, 25 → 50, 29,97 → 59,94 et 30 → 60), en UHD puis en 1080p. Si le 48 Hz manque pour un film, Kodi utilise le mode 59,94 ou 60 Hz correspondant lorsqu’il est disponible. La séquence A, AB, B, B, BC réutilise la texture de B. Elle conserve la durée et les horodatages audio. La répétition périodique peut rester visible sur les travellings. Les autres cas reviennent à l’interpolation standard.

Vérifier `AM9 MEMC cadence` avec `selected=2x` ou `selected=2x-repeat`, puis `AM9 MEMC cadence HDMI` et la fréquence effective. En régime stable à 23,976 sans coupure ni saut, le second mode vise 59,94 soumissions/s, 23,98 interpolations/s et environ 12 répétitions/s (`AM9 GLES 2x-repeat cached/s`). En MVC, `held` désigne toujours les retards de production. Une paire couvrant une unité écartée conserve quatre subdivisions.

Le patch `common_drivers-02-hdmitx-48hz-tmds.patch` est nécessaire sur S6. Le pilote Amlogic réservait tous les modes 48 Hz au transport FRL, absent de cette puce, et les retirait donc de la liste même si l’écran les annonce. Le 1080p48 (148,5 MHz) et le 2160p48 (594 MHz) passent en TMDS comme leurs équivalents 60 Hz. Vérifier avec `grep 48 /sys/class/amhdmitx/amhdmitx0/disp_cap`. Si rien n’apparaît, chercher les VIC 111 à 116 dans `/sys/class/amhdmitx/amhdmitx0/edid` : leur absence signifie que l’écran n’annonce pas le 48 Hz.

Laisser le projecteur en détection automatique. Le MEMC conserve le Top/Bottom et le SBS et convertit le MVC en SBS. La signalisation HDMI suit le format de sortie et revient en 2D à l’arrêt. Les réglages Kodi de fréquence et la liste blanche des modes d’affichage restent applicables.

Kodi gère les menus 3D avec ses réglages habituels. Le MEMC annonce automatiquement le format de sortie assemblé (left_right ou top_bottom), y compris pour un MVC converti, sans demander un mode HDMI frame packing. Pour une activation sans dialogue, choisir le mode de lecture stéréoscopique préféré et le mode d’affichage préféré automatique dans Kodi. Le mode Demander conserve le dialogue de sélection. Le journal indique `AM9 MEMC Kodi stereo request=` lorsque le format change. La duplication des menus ne garantit pas que la seconde vue MVC a été décodée.

Sur un panoramique, comparer les profils sur le même plan. Vérifier les contours, les zones masquées, les coupures, l'ordre des yeux, les sauts avant/arrière, le décalage audio et les images perdues. Il n'y a pas de réencodage. Le coût total sur AM9 reste à mesurer.

## Périmètre

- Sources SDR progressives de 23 à 30 i/s environ, 8 bits 4:2:0, H.264, HEVC et MPEG-2. Limite de 1920 × 1080 en 2D, 3840 × 1080 pour une source déjà identifiée SBS et 1920 × 2160 en Top/Bottom. Le Top/Bottom nécessite une hauteur multiple de quatre. Une copie YUV par image source réorganise les deux vues pour le MEMC. Le rendu GLES place les vues au format choisi en une passe, y compris les images d’origine. Vérifier la ligne AM9 MEMC 3D puis views=2 dans AM9 GLES.
- MVC sur piste AVC avec avcC et paramètres de la vue dépendante, notamment mvcC, ou en Annex B identifié AMVC par Kodi. La lecture des ISO reste à valider. Pas de prise en charge MEMC des sources protégées, des entrées via fournisseur externe, du HDR ou des films UHD 2D.
- Fast conserve sa grille de 64 puis 16 pixels. Balanced et Detail sélectionnent séparément les déplacements avant et arrière parmi les candidats communs. Les deux champs sont écrits simultanément. Les passes locales vérifient la cohérence aller-retour et comparent les déplacements près des occultations. Balanced utilise des grilles supplémentaires de 6 et 4 pixels et Detail ajoute une grille de 2 pixels. Ces pas sont exprimés en pixels source approximatifs. Les shaders parcourent les grilles entières et écartent tôt les zones fiables. Le choix de mouvement est commun à Y, U et V.
- L’analyse classique peut commencer lors de la présentation d’une image source, sauf sur coupure. Kodi évite les synchronisations de tampons déjà en texture. La copie GE2D et les transferts des nouvelles sources restent nécessaires. Le contexte GLES reste celui de Kodi.
- Ultimate utilise ADLA si le pilote, la bibliothèque et les modèles sont présents. Sinon, Kodi tente RIFE sur le GPU en 128 × 64 à mi-intervalle, avec les shaders de calcul GLES quand ils sont disponibles.
- Les deux options sur Off rétablissent le choix normal du décodeur et de la fréquence à la prochaine ouverture. Revenir au mode automatique du projecteur si un mode 3D était forcé.
- Le son, les sous-titres et le choix du mode stéréoscopique restent gérés par Kodi.

## Vérification séparée du moteur

Dans les sources Kodi après application des correctifs, définir V sur le chemin absolu de xbmc/cores/VideoPlayer/DVDCodecs/Video. E désigne le dépôt edge264-mvc à la révision 4da0fc1c2b1134e5aebb330ba4146d5e5e69f255 avec ses tests. Depuis la racine CoreELEC, sur un hôte Linux x86-64 compatible, lancer les commandes suivantes.

```sh
cc -std=gnu11 -O3 -march=native -pthread -DNDEBUG -fwrapv -flax-vector-conversions -Wno-override-init -c "$E/src/edge264mvc.c" -o /tmp/am9-edge.o
c++ -std=c++20 -O3 -I"$V" tools/am9/check.cpp /tmp/am9-edge.o -pthread -o /tmp/am9-check
/tmp/am9-check "$E/tests/conformance/mvc/MVCRP_2.264"
```

Ce test vérifie les cadences, la remise à zéro et le décodage de deux vues. Pour tester séparément les quatre profils GLES sur Mesa avec EGL et les en-têtes GLES 3, définir R sur le répertoire des sources am9rife.

```sh
c++ -std=c++20 -O2 -I"$V/../../VideoRenderers" tools/am9/gles.cpp -lGLESv2 -lEGL -o /tmp/am9-gles
EGL_PLATFORM=surfaceless /tmp/am9-gles "$R/models/rife-v4.6/flownet.bin"
```

Remplacer le chemin des poids par `--no-model` pour tester les champs ADLA synthétiques et les profils 1 à 3 sans le réseau RIFE GLES.

La mire contrôle les plans YUV, la séparation des deux yeux, le réaffichage et les erreurs sur des objets mobiles et des panoramiques horizontaux, verticaux et en sens opposés de 5 à 30 pixels par intervalle. Les profils 1 à 3 sont évalués sur 24 scénarios chacun. MAE mesure l’erreur absolue moyenne de luminance sur 255. Le compteur large errors additionne les écarts supérieurs à 60 sur quatre instants intermédiaires. Elle ne mesure pas le débit réel de la box.

Pour tester les dimensions, les index, le refus des surfaces protégées et l’ordre des yeux sur l’hôte, définir D sur le répertoire common_drivers/drivers/media/video_processor/video_dev après application du patch. Le simulateur remplace GE2D et les fonctions du noyau.

```sh
t=$(mktemp -d)
sed '/^#include/d' "$D/am9_capture.h" > "$t/am9_capture.h"
cc -std=gnu11 -Wall -Werror -I"$t" tools/am9/capture-test.c -o "$t/check"
"$t/check"
```

## Essai ADLA sur Ugoos AM9 Pro

Sur l’AM9 Pro, le service `am9-adla.service` charge le module avant Kodi. Il vérifie l’identifiant matériel `s6_s905x5_ugoos_am9_pro` et ignore un pilote déjà chargé. Aucun modèle de test ni téléchargement au démarrage.

Le module reste hors du chargement générique pour les autres appareils. Si le chargement échoue, Kodi peut démarrer et utiliser le GPU.

Diagnostic facultatif en SSH avec `systemctl status am9-adla.service`, puis `am9-npu-test`. Ce dernier teste le classifieur et peut télécharger les données de test. La lecture normale ne le lance jamais.

Attendre `ADLA fish top1=2 expected=2` et un code de retour nul. Un échec 3 indique le refus du modèle, 4 l’entrée, 5 la sortie et 6 une classe inattendue. En cas d’échec, conserver la sortie complète et `dmesg | grep -i adla | tail -40`. Ce test ne mesure ni les performances de RIFE ni l’AI-SR.

## RIFE 4.6 sur ADLA (expérimental)

La commande facultative `am9-rife-test` mesure les durées sur un œil. Elle ne modifie aucun réglage Kodi.

Les modes ci-dessous sont internes. Les variantes Exact restent disponibles pour les essais du moteur.

| Mode | ADLA | Traitement |
|---|---|---|
| 0 | 128 × 64 Midpoint | Ancien traitement stabilisé, premier essai conseillé en MVC |
| 1 | 128 × 64 Exact | Réglage par défaut, premier essai conseillé en 2D |
| 2 | 192 × 96 Exact | Plus de détails, vérifier les délais sur la box |
| 3 | 192 × 96 Midpoint | Une inférence par paire et par œil, stabilisation GLES |
| 4 | Ultimate HD 256 × 128 Midpoint | Une inférence par paire et par œil, affinage GPU guidé par la luminance |

En 2D, Ultimate sélectionne le modèle 256 × 128 puis 192 × 96 ou 128 × 64 si les fichiers manquent.

À 23,976 i/s, le budget moyen pour les calculs ADLA est de 41,7 ms par paire, soit 20,85 ms par œil en stéréo avec le traitement séquentiel actuel. Vérifier aussi `submitted/s`, `skipped` et `fallbackFast` sur une scène de 30 secondes.

En 3D, Ultimate sélectionne le modèle 192 × 96 jusqu’à 25 i/s environ, puis 128 × 64. Avec le VPU en MVC et ADLA, deux fils préparent les yeux en parallèle. En MVC matériel, le décodeur prépare six paires au démarrage et après réinitialisation, puis les transmet dans l’ordre sans attendre la fin de chaque inférence. Le renderer dispose de six buffers de paires sources : le décodeur ne crée plus une entrée de file pour chaque phase interpolée. La phase de reconstruction est calculée à chaque rafraîchissement selon l’horloge de lecture, indépendamment de la cadence de capture. Les deux yeux partagent cette phase. Le décalage entre l’horloge de lecture et les rafraîchissements est suivi en continu : l’arrondi se fait autour de ce décalage, ce qui évite d’alterner images répétées et sautées lorsqu’il vaut environ un demi-rafraîchissement. La marge de démarrage de 120 ms sur l’horloge est distincte du préchargement des six paires (environ 209 ms entre la première et la sixième à 23,976 i/s). Une paire tardive peut être écartée, et la dernière vue disponible est conservée si la paire suivante manque. Les plans Y, U et V du MVC sont copiés indépendamment par GE2D au lieu de convertir plusieurs fois toute l’image. Une erreur de configuration GE2D réactive automatiquement la conversion précédente.

Le rendu stéréo conserve les cibles des deux yeux attachées pendant leur reconstruction. Si la cadence reste insuffisante pendant deux fenêtres de cinq secondes, le GPU réduit seulement la taille de la reconstruction intermédiaire (75 %, puis 50 % par axe). Les images décodées, le modèle ADLA et le format HDMI ne changent pas. Une ligne `AM9 GLES stereo warp` annonce chaque réduction. En cas d’anomalie chromatique, le paramètre de module `am9_planar_capture` permet de désactiver la capture optimisée avant de relancer le film.

La trace `AM9 VPU cadence` donne la cadence réelle de capture, le nombre de demandes sans image, les coûts de préparation et de synchronisation CPU. Les échantillons de détection de coupure et les entrées ADLA déjà calculées pour l’image précédente sont réutilisés pour éviter des accès DMA-BUF inutiles.

La ligne `AM9 MEMC MVC primed` confirme le préchargement. Dans le bilan, `aheadMs` est la marge moyenne signée entre la fin de la dernière paire disponible et le temps demandé. Une marge négative durable signifie que la production ne suit pas. La trace `AM9 MEMC MVC clock` mesure le retard de présentation en mode MVC piloté par l’écran, les rafraîchissements tenus faute de paire disponible et les paires devenues obsolètes. En MVC, `AM9 GLES MVC display-clock held=` distingue les sorties répétées des phases reconstruites ; `submitted/s` compte les ticks de présentation distincts, pas les images sources décodées. `AM9 VPU cadence source/s` reste la mesure de la cadence source. `AM9 RIFE prepare` chronomètre la préparation CPU des entrées en dehors de l’inférence.

Le micrologiciel MVC décode à peine plus vite que le temps réel. Le codec mesure son temps de décodage et prévoit la réserve au moment où chaque unité d’accès sera affichée. Si elle doit descendre sous quatre intervalles, il écarte avant décodage une unité isolée dont aucune vue ne sert de référence ; la paire voisine est alors interpolée sur deux intervalles. Deux images voisines ne sont jamais écartées et les autres images restent identiques au bit près (vérifié par `check.cpp`). La ligne `AM9 VPU MVC decoder` donne `waiting` (attentes du décodeur alors que son tampon compressé est plein), `starved` (attentes de données), `skipped=écartées/écartables`, `media/s` (durée de film produite, à comparer à 23,976), `decodeMs` (temps de décodage d’une paire, à comparer à 41,7 ms), `queuedMs` (film en attente dans le tampon compressé, limité à 1,25 s pour que les sauts agissent vite), l’horloge du décodeur et la charge mémoire. Un flux sans image écartable affiche `skipped=0/0` et ne profite pas du rattrapage. La ligne suivante, `AM9 VPU MVC units`, compte les unités NAL par type (`r` pour les références) : des `1=` et `20=` sans `r` sont nécessaires. Pour la charge mémoire, activer d’abord la mesure : `echo 1 > /sys/class/aml_ddr/mode`.

`diag.py`, copié sur la box et lancé pendant un film 3D (`python3 diag.py`), relève l’EDID, l’horloge mesurée du décodeur, ses registres et le temps de décodage de chaque vue. `--essais` compare en direct deux réglages du décodeur H.264 récent, puis les retire. Le rapport est écrit dans `/storage/am9-diag.txt`.

Hors MVC piloté par l’écran (où cette correction est désactivée pour préserver la cadence), pour une source stéréo en 192 × 96 Midpoint adaptatif, `trajectory=stereo-v1` indique une correction locale des déplacements à partir des deux images de luminance. Elle est désactivée si le débit de soumission descend sous 95 % de la cible lorsque les résultats ADLA dominent. Pour comparer le même passage sans correction, créer `touch /storage/.config/am9-no-stereo-refine` et rouvrir le film. Supprimer ce fichier pour réactiver la correction à la lecture suivante.

En MVC et en 2D Ultimate, `trajectory=aligned-v2` indique que les vecteurs RIFE sont recalés sur les images source avant la reconstruction. Le réseau ignore presque les mouvements inférieurs à un pixel de son entrée, soit 11 pixels de la source en 192 × 96 et 8 en 256 × 128. Le recalage part de ses vecteurs et corrige l’écart restant, des zones larges (64 pixels) aux petites (12 pixels). Sans correspondance (surface masquée, mouvement extrême), le vecteur RIFE est conservé. Ce calcul se fait sur le processeur, dans un fil de priorité réduite, pendant l’avance du décodeur : sur le GPU, il faisait tomber la cadence à 40 images/s. La ligne `AM9 RIFE align` donne sa durée par paire (`avgMs`, à comparer à 41,7 ms) et `late`, le nombre de paires laissées sans recalage faute de temps. Dans `AM9 RIFE ADLA interpolated=`, `aligned` compte les images reconstruites avec les vecteurs recalés. En 2D, l’avance est plus courte : une paire affichée avant la fin du calcul garde les vecteurs du réseau jusqu’à la suivante. Pour comparer le même passage sans ce recalage, créer `touch /storage/.config/am9-no-align` et rouvrir le film. Supprimer ce fichier pour le réactiver. Ce fichier est aussi nécessaire pour essayer `am9-hd-temporal`.

Dans la ligne `AM9 GLES MVC display-clock`, `redrawn` compte les dessins répétés d’un même tick. Si `skipped` augmente autant que `redrawn`, la boucle de rendu est seulement irrégulière. Si `skipped` augmente seul, des rafraîchissements sont manqués.

En MVC, le routage de capture vise directement decoder.h264mvc puis amlvideo et amvideo. En cas de délai dépassé, le journal contient la carte VFM et les compteurs du décodeur si disponibles. Pour le secours logiciel, `stereo` compte les paires complètes et `baseOnly` les images où la vue de base a été dupliquée faute de vue dépendante. Une valeur stereo durablement nulle signifie que la lecture reste en 2D. Dans le secours logiciel, la ligne AM9 MEMC MVC NAL compte les paramètres complémentaires (subsetSPS), les tranches de type 20 reçues (slices20) et celles refusées par edge264 (rejected20). La capture interroge directement la file non bloquante de video10. Si aucune première image ne sort en trois secondes de tentatives après ouverture du décodeur, Kodi tente de rejouer les paquets en logiciel. Vérifier `AM9 VPU MVC`, `AM9 VPU GE2D active` et `AM9 MEMC software reopen`. Le décodage logiciel de secours ne garantit pas la cadence.

En 2D, `trajectory=compact-v4` indique le rendu compact, sans recalage pour la première paire affichée.

Le thread ADLA partage les entrées déjà converties entre paires consécutives, avec au plus deux paires en attente. Il prépare une texture RGBA16F de huit octets par position et par œil (déplacement relatif, visibilité et canal réservé). La capture peut utiliser le partage DMA-BUF décrit plus haut.

La ligne `AM9 GLES profile` donne les moyennes par opération pour la soumission CPU et, si EXT_disjoint_timer_query est disponible, un échantillonnage GPU asynchrone. Les trois valeurs correspondent au transfert des plans source en cas de défaut de cache, au transfert et traitement du mouvement puis à la reconstruction YUV. Une valeur GPU sans échantillon valide est indisponible. Les opérations ne sont pas toutes exécutées à chaque image. Ces durées excluent la composition finale de Kodi et ne se somment pas pour obtenir le temps de présentation.

En Exact, le thread ADLA calcule les deux vecteurs et le masque de visibilité à chaque instant demandé par le décodeur. Le Mali recentre les deux déplacements selon la phase, conserve le masque et vérifie la trajectoire sur la luminance source avant de reconstruire les plans YUV. La trace `trajectory=anchored-v2` identifie cette correction. `am9-rife-test` mesure la sortie brute du NPU avant correction. Chaque résultat est publié dès que les deux yeux sont prêts en stéréo. Les images originales et les changements de plan ne demandent aucune inférence. Midpoint conserve la correction de trajectoire par la luminance source. L’option GPU compute concerne uniquement le chemin GLES sans ADLA.

En Exact et Midpoint sur ADLA, `visibility=v3` indique que le GPU renforce le choix de la surface visible lorsque les deux échantillons compensés divergent. Un masque à égalité reste neutre. Ce traitement utilise les lectures YUV déjà effectuées.

`AM9 RIFE ADLA completed` compte les champs calculés, avec la taille, le mode et le temps moyen pour toutes les vues. `interpolated` et `fallbackFast` distinguent les interpolations soumises avec le champ ADLA de celles reconstruites par Fast quand le résultat manque. En Exact, le choix est fait à chaque phase. Le niveau GLES 1 indique que Fast reste disponible. Contrôler aussi les images sautées et les intervalles supérieurs à 25 ms.

Pour le diagnostic, le fichier `/storage/.config/am9-disable-adla` désactive ADLA à la prochaine lecture et empêche le chargement au redémarrage. Le supprimer puis redémarrer pour rétablir le fonctionnement automatique.

### Reproduire les quatre blocs de chaque résolution

Dans un répertoire vide, lancer export-adla.py avec le chemin du fichier flownet.bin du paquet am9rife (NumPy 1.26.4, ONNX 1.17 et ONNX Runtime 1.21.1). Pour 192 × 96, ajouter --hd après le chemin, utiliser un autre répertoire et remplacer 64/s et 128/s dans la commande par 96/s et 192/s. Pour Ultimate HD, utiliser --ultimate et remplacer 64/s et 128/s par 128/s et 256/s. Le script vérifie les poids, exporte les quatre IFBlocks et prépare 24 paires synthétiques de calibration. Les modèles fournis proviennent du compilateur Khadas vim4_npu_sdk 0f7fd283983a623c2b4f3ae1f3135bbb85d24fc0, adla-toolkit-binary-3.1.7.4. La calibration des fichiers Ultimate HD fournis a utilisé une exécution NumPy des blocs flottants. La régénération avec ONNX Runtime peut produire des différences numériques. Le SDK nécessite Git LFS. Avec adla_convert dans le PATH, exécuter dans le même répertoire :

```sh
for i in 0 1 2 3; do
  s=$((8 >> i))
  c=12
  if [ "${i}" = 0 ]; then c=7; fi
  adla_convert --model-type onnx --model "if${i}.onnx" --inputs features \
    --input-shapes "${c},$((64/s)),$((128/s))" --dtypes float32 --outputs delta \
    --quantize-dtype int8 --source-file "cal${i}.txt" --target-platform PRODUCT_PID0XA005 \
    --batch-size 1 --outdir "out${i}" || exit 1
  cp "out${i}/if${i}_int8.adla" "if${i}.adla"
done
```
