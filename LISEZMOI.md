# YT Sampler : plugin VST3 pour FL Studio

Tu cherches une vidéo directement dans le plugin (ou tu colles un lien). Le plugin télécharge l'audio en .wav, trouve le **BPM** et la **tonalité** (avec les notes à mettre dans l'autotune), et tu glisses la forme d'onde dans la Playlist ou le Channel Rack de FL.

> À utiliser pour tes propres vidéos ou des sons libres de droits. Télécharger depuis YouTube va contre leurs conditions d'utilisation.

## 1. Installer les outils (une seule fois, sur Windows)

1. **Visual Studio 2022 Community** : pendant l'installation, coche « Développement Desktop en C++ ».
2. **CMake** : https://cmake.org/download (coche « Add CMake to PATH »).
3. **Git** : https://git-scm.com (CMake s'en sert pour récupérer JUCE tout seul).

## 2. Compiler le plugin

Ouvre un terminal dans le dossier `YTSampler` puis :

```
cmake -B build
cmake --build build --config Release
```

Le premier build prend quelques minutes, le temps de télécharger JUCE.
Le plugin se trouve ensuite ici :

```
build\YTSampler_artefacts\Release\VST3\YT Sampler.vst3
```

Copie ce `YT Sampler.vst3` dans `C:\Program Files\Common Files\VST3\`.

## 3. Ajouter yt-dlp et ffmpeg

Le plugin s'appuie sur deux programmes gratuits :

1. Crée le dossier `Documents\YT Sampler\tools\` (le plugin le crée aussi tout seul au premier lancement).
2. **yt-dlp** : télécharge `yt-dlp.exe` depuis https://github.com/yt-dlp/yt-dlp/releases/latest et mets-le dans `tools`.
3. **ffmpeg** : télécharge « ffmpeg-release-essentials.zip » sur https://www.gyan.dev/ffmpeg/builds, ouvre le zip, et copie `bin\ffmpeg.exe` dans `tools`.

Pense à mettre yt-dlp à jour de temps en temps (re-télécharge le .exe) : YouTube change souvent et les vieilles versions finissent par casser.

## 4. Dans FL Studio

1. *Options > Manage plugins > Find installed plugins*.
2. Ajoute **YT Sampler** comme instrument dans le Channel Rack.
3. À gauche, tape ta recherche (ex : « type beat Ninho ») et appuie sur Entrée.
   **Double-clique** sur une vidéo pour la télécharger. Tu peux aussi coller un lien à droite et cliquer sur **Télécharger**.
4. Quand c'est « Prêt », le BPM et la tonalité s'affichent en quelques secondes.
5. Attrape la forme d'onde et glisse-la dans la Playlist (clip audio) ou le Channel Rack (sampler FL).

### BPM et tonalité

- **BPM** : le chiffre principal, plus la moitié ou le double entre parenthèses (ex : « 140 (ou 70) »). Sur une prod trap, c'est souvent l'un ou l'autre selon comment tu comptes : choisis celui qui colle à ton projet FL.
- **Tonalité** : par exemple « La mineur (Am) ». La ligne en dessous donne les **notes à régler dans l'autotune**.
  Une gamme mineure et sa majeure relative (Am et Do majeur, par exemple) utilisent exactement les mêmes notes : pour l'autotune, les deux marchent.
- Si le plugin affiche « Pas sûr à 100 % », écoute et teste les deux propositions.
- C'est une détection automatique : très fiable sur une prod propre, moins sur un morceau avec beaucoup de voix ou de changements de tonalité.

Bonus :
- Le son est aussi jouable directement dans le plugin : la note C5 joue à vitesse normale, les autres touches le pitchent.
- Tous les sons sont rangés dans `Documents\YT Sampler\Sons` (bouton « Dossier des sons »).
- Le projet FL se souvient du dernier son chargé.
- Limite : 10 minutes par son.

## 5. Mises à jour

### yt-dlp : automatique
Une fois par jour maximum, à l'ouverture du plugin, yt-dlp se met à jour tout seul (seulement celui rangé dans `Documents\YT Sampler\tools`).
Pendant ces quelques secondes, les téléchargements et recherches sont mis en pause. Si une mise à jour a été installée, le plugin l'affiche.

### Le plugin : vérification via GitHub
À chaque ouverture, le plugin regarde s'il existe une version plus récente sur ton dépôt GitHub. Si c'est le cas, un bouton vert « Nouvelle version … dispo » apparaît en haut à droite ; il ouvre la page de téléchargement.
Ta version actuelle s'affiche à côté du titre (ex : v1.1.0).

Le plugin regarde les Releases du dépôt **Texgur/YTSampler** (déjà configuré, rien à faire).

**Publier une nouvelle version (GitHub compile tout seul) :**
1. Sur https://github.com/Texgur/YTSampler, onglet **Actions** > **Compiler et publier** > **Run workflow**.
2. Tape le numéro de version (plus grand que l'actuel, ex : `1.2.0`) et valide.
3. Environ 10 minutes plus tard, la Release est publiée avec le plugin compilé en .zip (onglet **Releases**).
4. Tous les YT Sampler plus anciens (le tien, ceux de tes potes) afficheront le bouton de mise à jour.

Pas besoin de Visual Studio pour ça : tu peux juste télécharger le .zip de la Release et copier `YT Sampler.vst3` dans `C:\Program Files\Common Files\VST3\`.

## Si ça bloque

- « yt-dlp introuvable » : vérifie que `yt-dlp.exe` est bien dans `Documents\YT Sampler\tools`.
- « ffmpeg manquant » : pareil avec `ffmpeg.exe`.
- Une erreur qui commence par `ERROR:` vient de yt-dlp : le plus souvent, il suffit de le mettre à jour.
