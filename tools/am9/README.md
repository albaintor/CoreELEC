# AM9 MEMC – prototype natif

Base CoreELEC fix3d d03d1bf, Kodi CoreELEC/xbmc 8fcd75758a0a1ef2d7939bfe75c9639c3195e7dc.
Le correctif se construit avec Kodi pour Amlogic-ce. Il ne faut installer aucun ZIP dans Kodi. La version 0.4.1 de l'extension ne fournit aucun composant nécessaire ici.

## Construction

Dans un environnement de compilation CoreELEC fonctionnel, depuis la racine du dépôt CoreELEC sur fix3d, créer une branche de test et appliquer le fichier avec git am. Pour tester la compilation du seul paquet dans une arborescence déjà préparée, utiliser les mêmes options que pour l'image de la box.

```sh
git switch -c essai-am9-memc fix3d
git am /chemin/AM9-MEMC-fix3d.patch
PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64 ./scripts/build_mt kodi
```

La commande compile le paquet, sans générer d’image installable. Intégrer ensuite le paquet par le processus de construction habituel de l’image fix3d. Le téléchargement de edge264-mvc est automatique au dépaquetage. Si l'ancienne source Kodi est déjà en cache, vérifier la présence du répertoire edge264 et du correctif kodi-11 dans les sources dépaquetées.

## Essai visuel

Dans Paramètres > Lecteur > Vidéos, section de lecture, AM9 MEMC 2D et AM9 MEMC 3D sont indépendants. Choix Off, Fast, Balanced (défaut) et Detail. Arrêter et relancer la vidéo pour appliquer. Vérifier dans kodi.log la ligne AM9 MEMC avec la cadence source et la cadence cible. Un flux incompatible doit rester sur le lecteur normal.

Activer l'ajustement de fréquence au démarrage et à l'arrêt, autoriser 2160p59,94 et 2160p60 si disponibles. Pour le MVC, le tampon vidéo 3840 × 1080 contient deux vues, affichées sur un écran 16/9 avec le mode HDMI 2D. Sélectionner manuellement SBS sur l'AWOL. En cas de retour en mode 3D automatique, vérifier le mode stéréoscopique de Kodi et le mode HDMI réellement négocié. Pour la comparaison en mode Off, revenir au mode de projection correspondant à la source originale.

Sur un panoramique, comparer les profils sur le même plan. Vérifier les contours, les zones masquées, les coupures, l'ordre des yeux, les sauts avant/arrière, le décalage audio et les images perdues. Ce traitement utilise le lecteur Kodi et un décodeur logiciel. Il n'y a pas de réencodage. Le coût total sur AM9 reste à mesurer.

## Périmètre

- Sources SDR progressives de 23 à 30 i/s environ, 8 bits 4:2:0, H.264, HEVC et MPEG-2. Limite de 1920 × 1080 en 2D, 3840 × 1080 pour une source déjà identifiée SBS.
- MVC sur piste AVC avec avcC et paramètres de la vue dépendante, notamment mvcC. Pas de prise en charge MEMC des ISO, du MVC Annex B, des sources protégées, des entrées via fournisseur externe, du HDR ou des films UHD 2D.
- Moteur CPU par blocs, indépendant par œil, avec décision commune sur les changements de plan. Des raccords entre blocs, des doubles contours et des erreurs de profondeur restent possibles. RIFE et les shaders du banc d'essai ne sont pas inclus. Le plan vidéo matériel amlvideo ne fournit pas directement les surfaces nécessaires.
- Audio et sous-titres suivent les chemins Kodi existants. La duplication des sous-titres et menus dans les deux vues SBS n'est pas implémentée. Si une vidéo saccade ou ne démarre pas, désactiver le niveau correspondant puis relancer.

## Vérification séparée du moteur

Dans les sources Kodi après application des correctifs, définir V sur le chemin absolu de xbmc/cores/VideoPlayer/DVDCodecs/Video. E désigne le dépôt edge264-mvc à la révision 4da0fc1c2b1134e5aebb330ba4146d5e5e69f255 avec ses tests. Depuis la racine CoreELEC, sur un hôte Linux x86-64 compatible, lancer les commandes suivantes.

```sh
cc -std=gnu11 -O3 -march=native -pthread -DNDEBUG -fwrapv -flax-vector-conversions -Wno-override-init -c "$E/src/edge264mvc.c" -o /tmp/am9-edge.o
c++ -std=c++20 -O3 -I"$V" tools/am9/check.cpp /tmp/am9-edge.o -pthread -o /tmp/am9-check
/tmp/am9-check "$E/tests/conformance/mvc/MVCRP_2.264"
```

Le test vérifie les cadences, la remise à zéro, le décodage de deux vues et l'absence de mélange entre elles sur une mire. Il ne mesure pas le débit réel de la box.
