# AM9 MEMC – prototype natif

Base CoreELEC fix3d d03d1bf, Kodi CoreELEC/xbmc 8fcd75758a0a1ef2d7939bfe75c9639c3195e7dc.
Le correctif se construit avec Kodi pour Amlogic-ce. Il ne faut installer aucun ZIP dans Kodi. La version 0.4.1 de l'extension ne fournit aucun composant nécessaire ici.

## Construction

Depuis une branche locale qui suit albaintor/CoreELEC, branche am9-native-memc, attendre la fin de toute compilation en cours. La capture nécessite le pilote et Kodi dans la même image. Pour passer de la version GPU seule à cette version, reconstruire les paquets concernés dans un environnement CoreELEC fonctionnel.

```sh
git pull --ff-only
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
./scripts/clean common_drivers
./scripts/clean linux
./scripts/clean kodi
make image
```

Le noyau intègre common_drivers au dépaquetage. Les sources edge264-mvc et les poids am9rife sont récupérés automatiquement. Conserver une image fonctionnelle pour revenir en arrière en cas de problème.

## Décodage expérimental Amlogic

Activer l’accélération amcodec et autoriser la résolution du fichier. Kodi tente le VPU pour les sources éligibles de largeur et hauteur paires. Le pilote amlvideo convertit les surfaces avec GE2D pendant le retrait de l’image sur /dev/video10. Les deux vues MVC sont réunies côte à côte avant la restitution de la surface au décodeur. Le chemin conserve une copie du tampon YUV vers Kodi et le transfert des textures GLES. Les images protégées, entrelacées ou encore compressées sont refusées.

En lecture, vérifier le journal avec la commande suivante.

```sh
grep -E 'AM9 (VPU|MEMC|GLES|RIFE)' /storage/.kodi/temp/kodi.log | tail -20
```

La ligne AM9 VPU selection donne les dimensions communiquées par le démultiplexeur. Le pilote accepte les tampons alignés sur 16 pixels jusqu’à 1088 lignes. Il retire le remplissage de chaque œil lorsque les dimensions visibles sont plus petites. AM9 GLES ready signale une première soumission. Toutes les cinq secondes, generated/s estime la cadence des sorties du codec par leur numéro de séquence, submitted/s compte les sorties distinctes envoyées au rendu (y compris les répétitions sur coupure) et interpolated/s les images intermédiaires seules. skipped indique les sorties qui n’ont pas atteint cette étape et display la fréquence rapportée par Kodi. Les champs gaps>25ms et maxGap repèrent les irrégularités de soumission. Ces mesures ne garantissent pas la cadence HDMI. Pour une source de 23,976 i/s, viser environ 59,94 soumissions/s et peu d’intervalles supérieurs à 25 ms hors pause, saut et changement de fréquence.

La ligne AM9 VPU GE2D active confirme le transfert d’une image. Pour un MKV MVC 1080p, attendre 3840x1080 et views=2. Pour un SBS déjà assemblé, views=1 décrit la surface décodée unique. La moyenne mesure les appels qui ont retourné une image, y compris GE2D et la copie. Elle exclut le temps passé à attendre les données et le rendu GPU. En cas d’échec, AM9 VPU capture failed annonce une tentative de reprise logicielle avec les derniers paquets conservés. Une coupure est possible jusqu’à la prochaine image clé.

Pour privilégier la fluidité, Detail et Ultimate peuvent passer à Balanced, puis Balanced à Fast. Le journal signale chaque baisse par AM9 GLES cadence fallback. Une fenêtre de cinq secondes doit perdre plus de 10 % des sorties avec un débit de soumission inférieur à 90 % de la cible. La cadence générée doit rester à ±10 % de la cible et la fréquence de Kodi atteindre au moins 97 % de celle-ci. Le profil choisi revient à la prochaine ouverture. Les réglages enregistrés restent inchangés.

## Essai visuel

Dans Paramètres > Lecteur > Vidéos, section de lecture, AM9 MEMC 2D et AM9 MEMC 3D sont indépendants. Choix Off, Fast, Balanced (défaut), Detail et Ultimate (RIFE 4.6 expérimental). Commencer par Fast. Arrêter et relancer la vidéo pour appliquer. Vérifier dans kodi.log la ligne AM9 MEMC avec la cadence source et la cadence cible. Un flux incompatible doit rester sur le lecteur normal.

Activer l'ajustement de fréquence au démarrage et à l'arrêt, autoriser 2160p59,94 et 2160p60 si disponibles. Pour le MVC, le tampon vidéo 3840 × 1080 contient deux vues, affichées sur un écran 16/9 avec le mode HDMI 2D. Sélectionner manuellement SBS sur l'AWOL. En cas de retour en mode 3D automatique, vérifier le mode stéréoscopique de Kodi et le mode HDMI réellement négocié. Pour la comparaison en mode Off, revenir au mode de projection correspondant à la source originale.

Sur un panoramique, comparer les profils sur le même plan. Vérifier les contours, les zones masquées, les coupures, l'ordre des yeux, les sauts avant/arrière, le décalage audio et les images perdues. Il n'y a pas de réencodage. Le coût total sur AM9 reste à mesurer.

## Périmètre

- Sources SDR progressives de 23 à 30 i/s environ, 8 bits 4:2:0, H.264, HEVC et MPEG-2. Limite de 1920 × 1080 en 2D, 3840 × 1080 pour une source déjà identifiée SBS.
- MVC sur piste AVC avec avcC et paramètres de la vue dépendante, notamment mvcC. Pas de prise en charge MEMC des ISO, du MVC Annex B, des sources protégées, des entrées via fournisseur externe, du HDR ou des films UHD 2D.
- Fast, Balanced et Detail partagent la recherche de mouvement à deux échelles adaptée de Home Media Catalog. Huit recherches parallèles proposent chacune un déplacement parmi 16 positions sur les axes horizontal et vertical. Une seconde passe vérifie les huit candidats dans les deux sens et affine le meilleur. Fast partage la recherche initiale sur 64 pixels et valide les mouvements localement à environ 16 pixels. Balanced travaille à 32 puis 16 pixels et Detail à 32 puis environ 11 pixels. Les trois plans YUV partagent la même décision de mélange. Les textures YUV et le champ de mouvement sont réutilisés pour plusieurs instants. Deux jeux de textures alternent pour la reconstruction.
- Ultimate utilise le réseau RIFE 4.6 à 128 × 64 par œil, à mi-intervalle. Les vecteurs et le masque sont adaptés aux autres instants avant reconstruction à la résolution de la source. Cette approximation réduit le coût et peut perdre des détails. Le temps réel sur Mali-G310 reste à vérifier. Les poids sont installés dans /usr/share/kodi/am9/flownet.bin. Si le réseau échoue, vérifier dans kodi.log le retour à Fast. En cas d’échec GLES, les images source sont répétées.
- Les deux options sur Off rétablissent le choix normal du décodeur et de la fréquence à la prochaine ouverture. Revenir au mode automatique du projecteur si le SBS était forcé.
- Audio et sous-titres suivent les chemins Kodi existants. La duplication des sous-titres et menus dans les deux vues SBS n'est pas implémentée. Si une vidéo saccade ou ne démarre pas, désactiver le niveau correspondant puis relancer.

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

La mire contrôle les plans YUV, la séparation des deux yeux, le réaffichage et les erreurs sur des objets mobiles et des panoramiques horizontaux, verticaux et en sens opposés de 5 à 30 pixels par intervalle. Les profils 1 à 3 sont évalués sur 24 scénarios chacun. MAE mesure l’erreur absolue moyenne de luminance sur 255. Le compteur large errors additionne les écarts supérieurs à 60 sur quatre instants intermédiaires. Elle ne mesure pas le débit réel de la box.

Pour tester les dimensions, les index, le refus des surfaces protégées et l’ordre des yeux sur l’hôte, définir D sur le répertoire common_drivers/drivers/media/video_processor/video_dev après application du patch. Le simulateur remplace GE2D et les fonctions du noyau.

```sh
t=$(mktemp -d)
sed '/^#include/d' "$D/am9_capture.h" > "$t/am9_capture.h"
cc -std=gnu11 -Wall -Werror -I"$t" tools/am9/capture-test.c -o "$t/check"
"$t/check"
```
