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

Activer l’accélération amcodec et autoriser la résolution du fichier. Kodi tente le VPU pour les sources éligibles de largeur et hauteur paires. Le pilote amlvideo convertit les surfaces avec GE2D pendant le retrait de l’image sur /dev/video10. Les deux vues MVC sont réunies côte à côte avant la restitution de la surface au décodeur. Par défaut, le chemin conserve une copie du tampon YUV vers Kodi et le transfert des textures GLES. Les images protégées, entrelacées ou encore compressées sont refusées.

### Essai DMA-BUF sur Amlogic-no

Cette option expérimentale demande la reconstruction de common_drivers, linux et kodi comme indiqué plus haut. Elle est désactivée par défaut. Activer le pilote ADLA comme d’habitude. Arrêter la lecture avant chaque changement de mode puis relancer le même extrait, idéalement 45 secondes de 1080p en Ultimate HD avec Adaptive quality.

| Mode | Commande SSH avant ouverture du film |
|---|---|
| Référence | `rm -f /storage/.config/am9-dmabuf /storage/.config/am9-dmabuf-no-egl` |
| Capture DMA-BUF et transfert GLES classique | `touch /storage/.config/am9-dmabuf /storage/.config/am9-dmabuf-no-egl` |
| Capture DMA-BUF et import EGL | `rm -f /storage/.config/am9-dmabuf-no-egl && touch /storage/.config/am9-dmabuf` |

La première image conserve la copie habituelle. Le pilote crée ensuite à la demande jusqu’à dix destinations contiguës sur heap-cached-codecmm. Il conserve le tampon de secours pour les images incompatibles et lorsque toutes les destinations sont occupées. Il ne partage ni les surfaces du décodeur ni les contenus protégés. La fermeture du lecteur libère les références du pilote. Le rendu conserve les descripteurs des textures jusqu’au signal de fin de lecture du GPU.

`AM9 VPU DMA-BUF active` compte les images partagées avec Kodi. Comparer ce nombre au compteur GE2D. La ligne `AM9 GLES DMA-BUF` compte les importations de ces images dans les trois textures R8 et les transferts classiques de ces mêmes images. Vérifier que `imported` augmente et que `uploaded=0`. Un refus EGL entraîne un repli automatique. Si l’image est incorrecte malgré un import réussi, utiliser le mode sans EGL ou revenir au mode de référence. Les fichiers témoins persistent après redémarrage.

Après les premières importations, `reused` compte les images pour lesquelles les trois noms de textures ont été réutilisés. Les EGLImage sont toujours créées pour chaque nouvelle surface. Si le pilote refuse la réaffectation, `retry=true` indique le retour aux textures neuves pour le reste de la session de rendu.

Pour tester les contours et la stabilité temporelle, sélectionner Ultimate HD (ADLA 256 × 128) avec adaptation activée et créer `touch /storage/.config/am9-hd-temporal` en SSH avant de rouvrir le film. Comparer le même passage sans le fichier (`rm -f /storage/.config/am9-hd-temporal`). Le compteur cumulatif `historyPairs` indique les paires consécutives éligibles, même si les contrôles locaux rejettent le lissage. Les deux yeux ont des historiques séparés. En MVC, vérifier `views=2`, la cadence, les replis Fast et la séparation des vues avant de conclure sur la qualité.

La suppression des copies explicites concerne GE2D → Kodi → textures GLES. Le VPU, la conversion GE2D, les lectures CPU pour ADLA et les sorties interpolées restent nécessaires. Le pilote graphique peut encore effectuer des copies internes. Comparer les moyennes de capture, la cadence et les pertes à réglages identiques.

En lecture, vérifier le journal avec la commande suivante.

```sh
grep -E 'AM9 (VPU|MEMC|GLES|RIFE)' /storage/.kodi/temp/kodi.log | tail -20
```

La ligne AM9 VPU selection donne les dimensions communiquées par le démultiplexeur. Le pilote accepte les tampons alignés sur 16 pixels jusqu’à 1088 lignes. Il retire le remplissage de chaque œil lorsque les dimensions visibles sont plus petites. AM9 GLES ready signale une première soumission. Toutes les cinq secondes, generated/s estime la cadence des sorties du codec par leur numéro de séquence, submitted/s compte les sorties distinctes envoyées au rendu (y compris les répétitions sur coupure) et interpolated/s les images intermédiaires seules. skipped indique les sorties qui n’ont pas atteint cette étape et display la fréquence rapportée par Kodi. Les champs gaps>25ms et maxGap repèrent les irrégularités de soumission. Ces mesures ne garantissent pas la cadence HDMI. Pour une source de 23,976 i/s, viser environ 59,94 soumissions/s et peu d’intervalles supérieurs à 25 ms hors pause, saut et changement de fréquence.

La ligne AM9 VPU GE2D active confirme le transfert d’une image. Pour un MKV MVC 1080p, attendre 3840x1080 et views=2. Pour un SBS ou Top/Bottom déjà assemblé, views=1 décrit la surface décodée unique. La moyenne mesure les appels qui ont retourné une image, y compris GE2D et la copie. Elle exclut le temps passé à attendre les données et le rendu GPU. En cas d’échec, AM9 VPU capture failed annonce une tentative de reprise logicielle avec les derniers paquets conservés. Une coupure est possible jusqu’à la prochaine image clé.

AM9 MEMC - Adaptive quality est actif par défaut. En cas de pertes, le moteur retire d’abord une passe de raffinement par fenêtre de mesure, de la plus fine à la plus large. Ultimate réduit d’abord la résolution si nécessaire, puis passe au calcul à mi-intervalle. Lorsque ces allègements sont épuisés, Detail ou Ultimate peuvent passer à Balanced sans passes fines, puis à Fast. Les lignes reduced work indiquent les changements intermédiaires. Pour comparer à qualité fixe, désactiver cette option et relancer la lecture. La récupération en cas d’erreur GLES reste active. Le journal signale chaque baisse par AM9 GLES cadence fallback. Une fenêtre de cinq secondes doit perdre plus de 5 % des sorties avec un débit de soumission inférieur à 95 % de la cible. La cadence générée doit rester à ±10 % de la cible et la fréquence de Kodi atteindre au moins 97 % de celle-ci. En cas de saturation extrême de RIFE, un contrôle dès deux secondes permet un passage direct à Fast si les soumissions tombent sous 40 % de la cible, avec une production entre 30 et 110 % de la cible et plus d’une sortie sur trois perdue. Le profil choisi revient à la prochaine ouverture. Les réglages enregistrés restent inchangés.

## Essai visuel

Dans Paramètres > Lecteur > Vidéos, section de lecture, AM9 MEMC 2D et AM9 MEMC 3D sont indépendants. Choix Off, Fast, Balanced (défaut), Detail et Ultimate (RIFE 4.6 expérimental). Commencer par Fast. Arrêter et relancer la vidéo pour appliquer. Vérifier dans kodi.log la ligne AM9 MEMC avec la cadence source et la cadence cible. Un flux incompatible doit rester sur le lecteur normal.

Activer l'ajustement de fréquence au démarrage et à l'arrêt, autoriser 2160p59,94 et 2160p60 si disponibles. Pour le MVC, le tampon vidéo 3840 × 1080 contient deux vues, affichées sur un écran 16/9 dans une trame 2160p. Dans « AM9 MEMC 3D output », Auto conserve le Top/Bottom pour les entrées top_bottom et bottom_top et sort le MVC et le SBS en SBS. On peut aussi imposer SBS ou Top/Bottom à la prochaine lecture. « AM9 MEMC 3D - Automatic HDMI switching » est activé par défaut. Laisser le projecteur en automatique. Le lecteur écrit 3dlr pour le SBS, 3dtb pour le Top/Bottom et 3doff à l’arrêt ou au retour en 2D. Un changement de résolution ou une réinitialisation de l’affichage réarme la signalisation. Vérifier `AM9 MEMC HDMI command=` dans kodi.log. Le succès confirme l’écriture dans le pilote, sans attester la présence de deux vues distinctes. Désactiver cette option et rouvrir le film pour revenir à la sélection manuelle sur les équipements incompatibles.

Pour les menus stéréoscopiques, activer « AM9 MEMC 3D - Stereoscopic Kodi menus », choisir le mode de lecture stéréoscopique préféré, la préférence d’affichage automatique et la sortie du mode 3D à l’arrêt. Relancer le film. Kodi reçoit le format assemblé (left_right ou top_bottom) et conserve la demande de fréquence du MEMC. Les menus utilisent le mode stéréoscopique natif de Kodi, qui peut aussi émettre sa propre signalisation HDMI. Si nécessaire, désactiver l’option et rouvrir le film. En cas de retour en mode 3D automatique, vérifier le mode stéréoscopique de Kodi et le mode HDMI réellement négocié. Pour la comparaison en mode Off, revenir au mode de projection correspondant à la source originale.

Sur un panoramique, comparer les profils sur le même plan. Vérifier les contours, les zones masquées, les coupures, l'ordre des yeux, les sauts avant/arrière, le décalage audio et les images perdues. Il n'y a pas de réencodage. Le coût total sur AM9 reste à mesurer.

## Périmètre

- Sources SDR progressives de 23 à 30 i/s environ, 8 bits 4:2:0, H.264, HEVC et MPEG-2. Limite de 1920 × 1080 en 2D, 3840 × 1080 pour une source déjà identifiée SBS et 1920 × 2160 en Top/Bottom. Le Top/Bottom nécessite une hauteur multiple de quatre. Une copie YUV par image source réorganise les deux vues pour le MEMC. Le rendu GLES place les vues au format choisi en une passe, y compris les images d’origine. Vérifier la ligne AM9 MEMC 3D puis views=2 dans AM9 GLES.
- MVC sur piste AVC avec avcC et paramètres de la vue dépendante, notamment mvcC, ou en Annex B identifié AMVC par Kodi. La lecture des ISO reste à valider. Pas de prise en charge MEMC des sources protégées, des entrées via fournisseur externe, du HDR ou des films UHD 2D.
- Fast conserve sa grille de 64 puis 16 pixels. Balanced et Detail sélectionnent séparément les déplacements avant et arrière parmi les candidats communs. Les deux champs sont écrits simultanément. Les passes locales vérifient la cohérence aller-retour et comparent les déplacements près des occultations. Balanced utilise des grilles supplémentaires de 6 et 4 pixels et Detail ajoute une grille de 2 pixels. Ces pas sont exprimés en pixels source approximatifs. Les shaders parcourent les grilles entières et écartent tôt les zones fiables. Le choix de mouvement est commun à Y, U et V.
- L’analyse classique peut commencer lors de la présentation d’une image source, sauf sur coupure. Kodi évite les synchronisations de tampons déjà en texture. La copie GE2D et les transferts des nouvelles sources restent nécessaires. Le contexte GLES reste celui de Kodi.
- Sans pilote ADLA, Ultimate utilise RIFE 4.6 sur le GPU avec des proportions conservées. AM9 RIFE - Motion analysis propose 128 × 64 à mi-intervalle, 128 × 64 à chaque phase (défaut) ou 256 × 160 à chaque phase. Le mode à mi-intervalle adapte les déplacements à chaque instant. Les modes Exact recalculent les vecteurs et le masque à l’instant demandé. Ils peuvent perdre beaucoup d’images. Les poids sont installés dans /usr/share/kodi/am9/flownet.bin.
- En réglages avancés, AM9 RIFE - GPU compute active les convolutions résiduelles par groupes de 64 invocations avec mémoire partagée si GLES 3.1 est disponible. En mode GLES, la ligne AM9 RIFE donne la taille, exact et compute. En cas d’indisponibilité, le moteur revient aux shaders de fragments. Un échec du réseau déclenche Fast. Avec le pilote chargé, Ultimate sélectionne le calcul ADLA décrit ci-dessous.
- Les deux options sur Off rétablissent le choix normal du décodeur et de la fréquence à la prochaine ouverture. Revenir au mode automatique du projecteur si un mode 3D était forcé.
- Audio et sous-titres suivent les chemins Kodi existants. La duplication des sous-titres et menus dans les deux vues n'est pas implémentée. Si une vidéo saccade ou ne démarre pas, désactiver le niveau correspondant puis relancer.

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

Pour mettre à jour une image qui comporte déjà la capture GE2D, conserver les compilations de Linux et common_drivers. Mettre à jour la branche, nettoyer uniquement Kodi et reconstruire l’image avec les variables de la section Construction.

Sur Amlogic-no aarch64, les paquets adla-aml et libadla-aml installent le pilote Khadas 1.4.0.3 et les bibliothèques propriétaires VIM4 de génération 1.4. Le module reste hors du répertoire de chargement automatique. Le test vérifie l’identifiant du DT avant toute tentative de chargement. Fermer la lecture et conserver une image de secours, car ce pilote expérimental peut bloquer la box.

En SSH, lancer `am9-npu-test --load`. La commande charge le module jusqu’au redémarrage, recherche /dev/adla0 et lance le classifieur Linux sur l’exemple S905X5 du SDK Khadas. Sans --load, le pilote doit déjà être chargé. Le premier essai nécessite Internet pour deux téléchargements vérifiés par SHA-256 dans /storage/.cache/am9-adla.

Attendre `ADLA fish top1=2 expected=2` et un code de retour nul. Un échec 3 indique le refus du modèle, 4 l’entrée, 5 la sortie et 6 une classe inattendue. En cas d’échec, conserver la sortie complète et `dmesg | grep -i adla | tail -40`. Ce test ne mesure ni les performances de RIFE ni l’AI-SR.

## RIFE 4.6 sur ADLA (expérimental)

Depuis une image qui comporte déjà les paquets ADLA, nettoyer seulement libadla-aml et kodi avant de reconstruire. Le pilote reste manuel. Après le démarrage, hors lecture, exécuter `am9-npu-test --load`, puis `am9-rife-test`. Ce test mesure un œil pour les tailles 128 et 192 aux phases 0,5, 0,2 et 0,8, puis en 256 × 128 à la phase 0,5. Les déplacements attendus changent avec la phase. Une erreur 7 indique un écart de plus de 1,5 pixel sur la translation de huit pixels. Les codes 10 à 13 concernent l’entrée, 20 à 23 la sortie et 30 à 33 les valeurs du bloc indiqué par le dernier chiffre.

Choisir Ultimate puis AM9 RIFE - Motion analysis. Relancer la vidéo après chaque changement. Le réglage est commun aux lectures 2D et 3D.

| Mode | ADLA | Traitement |
|---|---|---|
| 0 | 128 × 64 Midpoint | Ancien traitement stabilisé, premier essai conseillé en MVC |
| 1 | 128 × 64 Exact | Réglage par défaut, premier essai conseillé en 2D |
| 2 | 192 × 96 Exact | Plus de détails, vérifier les délais sur la box |
| 3 | 192 × 96 Midpoint | Une inférence par paire et par œil, stabilisation GLES |
| 4 | Ultimate HD 256 × 128 Midpoint | Une inférence par paire et par œil, affinage GPU guidé par la luminance |

Ultimate HD est expérimental. Commencer en 2D à 23,976 i/s. Avec Adaptive quality désactivé, la trace `trajectory=guided-hd` confirme le passage dans le nouveau rendu. Le GPU vérifie les vecteurs sur la grille du modèle puis compare les trajectoires voisines sur une grille au quart des dimensions source, plafonnée à 480 × 270 par œil. Il réutilise le résultat aux phases suivantes de la paire. Sans ADLA, le mode 4 utilise le repli GLES 128 × 64 Midpoint.

À 23,976 i/s, le budget moyen pour les calculs ADLA est de 41,7 ms par paire, soit 20,85 ms par œil en stéréo avec le traitement séquentiel actuel. Vérifier aussi `submitted/s`, `skipped` et `fallbackFast` sur une scène de 30 secondes.

En stéréo avec Adaptive quality, les demandes ADLA 1 à 4 utilisent 192 × 96 Midpoint jusqu’à 25 i/s puis 128 × 64 Midpoint au-delà. Le mode 0 reste inchangé. Vérifier `AM9 RIFE stereo requested=4 effective=3` pour une source 23,976 i/s. La phase de préparation et GLES utilisent le même rapport d’image pour le Half Top/Bottom. Désactiver Adaptive quality pour tester le profil demandé sans adaptation.

Pour une source stéréo en 192 × 96 Midpoint adaptatif, `trajectory=stereo-v1` indique une correction locale des déplacements à partir des deux images de luminance. Elle est désactivée si le débit de soumission descend sous 95 % de la cible lorsque les résultats ADLA dominent. Pour comparer le même passage sans correction, créer `touch /storage/.config/am9-no-stereo-refine` et rouvrir le film. Supprimer ce fichier pour réactiver la correction à la lecture suivante.

En MVC, le routage de capture vise directement decoder.h264mvc puis amlvideo et amvideo. En cas de délai dépassé, le journal contient la carte VFM et les compteurs du décodeur si disponibles. Pour le secours logiciel, `stereo` compte les paires complètes et `baseOnly` les images où la vue de base a été dupliquée faute de vue dépendante. Une valeur stereo durablement nulle signifie que la lecture reste en 2D. Dans le secours logiciel, la ligne AM9 MEMC MVC NAL compte les paramètres complémentaires (subsetSPS), les tranches de type 20 reçues (slices20) et celles refusées par edge264 (rejected20). La capture interroge directement la file non bloquante de video10. Si aucune première image ne sort en trois secondes de tentatives après ouverture du décodeur, Kodi tente de rejouer les paquets en logiciel. Vérifier `AM9 VPU MVC`, `AM9 VPU GE2D active` et `AM9 MEMC software reopen`. Le décodage logiciel de secours ne garantit pas la cadence.

En 2D avec **Adaptive quality** actif, les modes ADLA 2, 3 et 4 passent par `trajectory=compact-v4`. Commencer par le mode 2 (192 × 96 Exact) pour les mouvements rapides. En mode compact avec projection=false, le GPU vérifie les déplacements sur trois points par candidat à la résolution du modèle. En mode 4 cette passe remplace aussi la grille 480 × 270. Les modes 2 et 4 démarrent directement avec `projection=true` lorsque Adaptive quality est actif. Le mode 3 peut y passer après une perte de cadence. Ce réglage conserve le recentrage des vecteurs et la visibilité sans recherche locale pour le reste de la lecture. Désactiver Adaptive quality et rouvrir le film pour retrouver la recherche complète.

Le thread ADLA partage les entrées déjà converties entre paires consécutives, avec au plus deux paires en attente. Il prépare une texture RGBA16F de huit octets par position et par œil (déplacement relatif, visibilité et canal réservé). La capture peut utiliser le partage DMA-BUF décrit plus haut.

La ligne `AM9 GLES profile` donne les moyennes par opération pour la soumission CPU et, si EXT_disjoint_timer_query est disponible, un échantillonnage GPU asynchrone. Les trois valeurs correspondent au transfert des plans source en cas de défaut de cache, au transfert et traitement du mouvement puis à la reconstruction YUV. Une valeur GPU sans échantillon valide est indisponible. Les opérations ne sont pas toutes exécutées à chaque image. Ces durées excluent la composition finale de Kodi et ne se somment pas pour obtenir le temps de présentation.

En Exact, le thread ADLA calcule les deux vecteurs et le masque de visibilité à chaque instant demandé par le décodeur. Le Mali recentre les deux déplacements selon la phase, conserve le masque et vérifie la trajectoire sur la luminance source avant de reconstruire les plans YUV. La trace `trajectory=anchored-v2` identifie cette correction. `am9-rife-test` mesure la sortie brute du NPU avant correction. Chaque résultat est publié dès que les deux yeux sont prêts en stéréo. Les images originales et les changements de plan ne demandent aucune inférence. Midpoint conserve la correction de trajectoire par la luminance source. L’option GPU compute concerne uniquement le chemin GLES sans ADLA.

En Exact et Midpoint sur ADLA, `visibility=v3` indique que le GPU renforce le choix de la surface visible lorsque les deux échantillons compensés divergent. Un masque à égalité reste neutre. Ce traitement utilise les lectures YUV déjà effectuées.

`AM9 RIFE ADLA completed` compte les champs calculés, avec la taille, le mode et le temps moyen pour toutes les vues. `interpolated` et `fallbackFast` distinguent les interpolations soumises avec le champ ADLA de celles reconstruites par Fast quand le résultat manque. En Exact, le choix est fait à chaque phase. Le niveau GLES 1 indique que Fast reste disponible. Contrôler aussi les images sautées et les intervalles supérieurs à 25 ms.

Pour forcer l’ancien chemin Ultimate GLES, créer `/storage/.config/am9-disable-adla` et rouvrir le film. Supprimer ce fichier pour réactiver ADLA. Sans pilote, Ultimate reprend les réglages GLES. Les autres profils conservent leur chemin habituel.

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
