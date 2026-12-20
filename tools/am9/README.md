# AM9 MEMC – prototype natif

Base CoreELEC fix3d d03d1bf, Kodi CoreELEC/xbmc 8fcd75758a0a1ef2d7939bfe75c9639c3195e7dc.
Le correctif se construit avec Kodi pour Amlogic-ce. Il ne faut installer aucun ZIP dans Kodi. La version 0.4.1 de l'extension ne fournit aucun composant nécessaire ici.

## Construction

Depuis un clone du dépôt albaintor/CoreELEC avec les dépendances de compilation installées, utiliser la branche de test.

```sh
git fetch origin am9-native-memc
git switch am9-native-memc
git pull --ff-only origin am9-native-memc
PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64 ./scripts/build_mt kodi
```

La commande compile le paquet, sans générer d’image installable. Intégrer ensuite le paquet par le processus de construction habituel de l’image fix3d. Le téléchargement de edge264-mvc et du modèle am9rife est automatique au dépaquetage. Si l'ancienne source Kodi est déjà en cache, vérifier la présence du répertoire edge264 et du correctif kodi-11 dans les sources dépaquetées.

## Essai visuel

Dans Paramètres > Lecteur > Vidéos, section de lecture, AM9 MEMC 2D et AM9 MEMC 3D sont indépendants. Choix Off, Fast, Balanced (défaut), Detail et Ultimate (RIFE 4.6 expérimental). Commencer par Fast. Arrêter et relancer la vidéo pour appliquer. Vérifier dans kodi.log la ligne AM9 MEMC avec la cadence source et la cadence cible. Un flux incompatible doit rester sur le lecteur normal.

Activer l'ajustement de fréquence au démarrage et à l'arrêt, autoriser 2160p59,94 et 2160p60 si disponibles. Pour le MVC, le tampon vidéo 3840 × 1080 contient deux vues, affichées sur un écran 16/9 avec le mode HDMI 2D. Sélectionner manuellement SBS sur l'AWOL. En cas de retour en mode 3D automatique, vérifier le mode stéréoscopique de Kodi et le mode HDMI réellement négocié. Pour la comparaison en mode Off, revenir au mode de projection correspondant à la source originale.

Sur un panoramique, comparer les profils sur le même plan. Vérifier les contours, les zones masquées, les coupures, l'ordre des yeux, les sauts avant/arrière, le décalage audio et les images perdues. Ce traitement utilise le lecteur Kodi et un décodeur logiciel. Il n'y a pas de réencodage. Le coût total sur AM9 reste à mesurer.

## Périmètre

- Sources SDR progressives de 23 à 30 i/s environ, 8 bits 4:2:0, H.264, HEVC et MPEG-2. Limite de 1920 × 1080 en 2D, 3840 × 1080 pour une source déjà identifiée SBS.
- MVC sur piste AVC avec avcC et paramètres de la vue dépendante, notamment mvcC. Pas de prise en charge MEMC des ISO, du MVC Annex B, des sources protégées, des entrées via fournisseur externe, du HDR ou des films UHD 2D.
- Fast, Balanced et Detail calculent les vecteurs par blocs de 32, 24 ou 16 pixels en OpenGL ES 3. Les textures YUV et le champ de mouvement sont réutilisés pour plusieurs instants. Le décodage reste logiciel car le plan amlvideo ne fournit pas directement les surfaces nécessaires.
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

La mire contrôle les plans YUV et la séparation des deux yeux. Elle ne mesure pas le débit réel de la box.
