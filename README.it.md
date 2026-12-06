# zork-I-II-III-ps5 (homebrew PS5)

[English](README.md) · **Italiano**

**La trilogia di Zork** su PlayStation 5: *Zork I: The Great Underground
Empire*, *Zork II: The Wizard of Frobozz* e *Zork III: The Dungeon Master*,
giocati come si deve: scrivendo i comandi. Avvia l'app, scegli un gioco tra
le tre schede e scrivi con una tastiera USB o con il controller.

![selezione del gioco](docs/picker.png)

![anteprima](docs/preview.png)

Non è una riscrittura dei giochi. Nel 2025 Microsoft ha pubblicato il codice
sorgente originale della trilogia di Infocom con licenza MIT
([historicalsource/zork1](https://github.com/historicalsource/zork1),
[zork2](https://github.com/historicalsource/zork2),
[zork3](https://github.com/historicalsource/zork3)). Ogni repository contiene
i sorgenti ZIL e lo story file compilato da essi (`COMPILED/zork1.z3`
release 119 / serial 880429, `zork2.z3` release 63 / serial 860811,
`zork3.z3` release 25 / serial 860811). Infocom non ha mai distribuito
codice nativo: per ogni piattaforma scriveva un piccolo interprete
*Z-machine* che eseguiva gli stessi story file. zork-I-II-III-ps5 fa lo
stesso per la PS5:

- `src/zmachine.c`: un interprete Z-machine versione 3 scritto da zero
  seguendo lo [Z-Machine Standards Document 1.1](https://inform-fiction.org/zmachine/standards/z1point1/),
  con salvataggi, riga di stato e checksum di `verify`
- `src/term.c`: un terminale testuale disegnato direttamente nel framebuffer
  della PS5 (76x33 caratteri, a capo automatico, 600 righe di scrollback,
  editor della riga di comando)
- `src/keymap.c`: i tasti della tastiera USB (letta con la libreria di
  sistema `libSceKeyboard`) trasformati in caratteri, layout americano (US)
- `src/launcher.c`: la schermata di scelta del gioco, con le sue tre schede
- `src/main.c`: video, controller, tastiera, finestra di sistema come
  ripiego, salvataggi, ciclo principale

I tre story file e le schede vengono incorporati nell'eseguibile durante
la build, quindi non c'è nient'altro da copiare sulla console.

## Scelta del gioco

L'app si apre sulla schermata di scelta. Il cursore parte dall'ultimo gioco
giocato (ricordato in `/data/zork-I-II-III-ps5/last_game.txt`).

| Scelta del gioco | Controller | Tastiera |
|---|---|---|
| scegli | croce sinistra / destra | frecce |
| gioca | X | Invio, oppure 1 / 2 / 3 |
| esci | OPTIONS tenuto premuto 2 s | Ctrl+Q |

## Comandi nel gioco

**Tastiera USB**: collegala e scrivi; il comando compare nella riga di
comando del gioco. Una tastiera collegata a gioco avviato viene trovata in
pochi secondi.

| Tastiera | |
|---|---|
| Invio / Backspace / Esc | invia / cancella / svuota la riga |
| Su / Giù | comando precedente / successivo |
| Pag Su / Pag Giù, Home / Fine | scorre il testo |
| F1 | aiuto |
| Ctrl+Q | esci |

**Con il controller** i comandi si compongono da due menu di parole divise
per categoria: ne apri uno, scegli una parola con la croce direzionale e X
la aggiunge alla riga di comando; poi X di nuovo invia il comando. Quadrato o
il touchpad aprono la finestra di testo della PS5 con la tastiera a schermo
(in inglese), per tutto quello che non è nei menu. `make test` controlla che
ogni parola dei menu sia nel dizionario del gioco in cui è proposta.

| Controller | |
|---|---|
| L1 | azioni: *Look* (`look`, `examine`, `read`, `search`, `inventory`), *Objects* (`take`, `drop`, `put`, `open`…), *Use* (`turn on`, `move`, `tie`, `unlock`…), *Fight* (`attack`, `kill`), *Game* (`again`, `wait`, `score`, `diagnose`, `save`, `restore`, `quit`, `y`…) |
| R1 | luoghi e parole: *Directions* (anche `northeast`…`southwest`, `up`, `down`, `in`, `out`), *Moving* (`go`, `enter`, `climb`, `board`…), *Words* (`with`, `on`, `to`, `all`, `it`, `except`…), *Things*, diverse per ogni gioco (Zork I: `leaflet`, `mailbox`, `troll`…; Zork II: `unicorn`, `dragon`, `wizard`…; Zork III: `staff`, `cloak`, `amulet`…) |
| nel menu: croce su / giù, X, Cerchio | sceglie / aggiunge la parola / chiude il menu (L1 e R1 cambiano menu) |
| X | invia il comando |
| Triangolo | salva la partita (`save`) |
| Cerchio | cancella l'ultima parola |
| croce su / giù, L2 / R2 | scorre il testo di tre righe / una pagina |
| Quadrato, Touchpad | apre la finestra di testo di sistema |
| OPTIONS | mostra di nuovo l'aiuto; tenuto premuto 2 s esce |

`quit` in un gioco (confermando) chiude l'app; `license` mostra i crediti e
la licenza.

**Ogni gioco ha il suo file di salvataggio**, quindi i tre non si
sovrascrivono mai: `save` e `restore` usano
`/data/zork-I-II-III-ps5/zork1.sav`, `zork2.sav` o `zork3.sav`. Se il file
non si può scrivere, la partita resta salvata in memoria finché l'app è
aperta (e solo lo stesso gioco può ricaricarla).

Il gioco è in inglese e capisce il vocabolario classico: `look`,
`inventory`, `take`, `drop`, `open`, `examine`, `read`,
`attack ... with ...`, `score`, `diagnose`, `verbose`, `brief`… Zork è
precedente ad abbreviazioni come `x` per `examine`.

## Output

| Output | Cos'è | Come si usa |
|---|---|---|
| `output/FAKE99603.ffpfsc` | app nativa (eboot.bin fake-signed) in un'immagine PFS compressa | montata da ShadowMountPlus, compare come *Zork I-II-III* nella home |
| `output/FAKE99603/` | la stessa app, come cartella | copiata via FTP in `/data/homebrew/` |

> ⚠️ Per console PS5 jailbroken, a scopo didattico. Il codice non usa file
> Sony: le librerie di sistema sono raggiunte tramite gli stub pubblici del
> payload SDK.

## Struttura

```
src/zmachine.c/.h   interprete Z-machine v3 (senza libc, indipendente dalla piattaforma)
src/term.c/.h       terminale testuale sul framebuffer tiled
src/keymap.c/.h     codici HID in caratteri (layout US), ripetizione tasti
src/menus.h         i menu di parole del controller (parole comuni + oggetti di ogni gioco)
src/launcher.c/.h   la schermata di scelta (schede, evidenziazione, titoli)
src/main.c          video, controller, tastiera, finestra di testo, salvataggi, ciclo principale
src/ps5_api.h       prototipi delle funzioni di sistema usate
app/sce_sys/        param.json e icon0.png dell'app (nostra: ZORK / I-II-III nel font 8x8)
app/art/            le tre schede della schermata di scelta (nostre, disegnate da scripts/make-art.py)
scripts/            download dipendenze, generazione header, icona, build ffpfsc + controllo eboot
tests/              test sull'host: una partita scriptata per ogni Zork, terminale,
                    keymap, parole dei menu, schermata di scelta, anteprime
```

Il codice di terze parti **non** è nella repository: `make deps` lo scarica in
`../deps` (o `DEPS_DIR`) a commit/versioni fissati, e la build trasforma gli
story file, le schede e il font in header dentro `build/gen/`:

- [historicalsource/zork1](https://github.com/historicalsource/zork1),
  [zork2](https://github.com/historicalsource/zork2),
  [zork3](https://github.com/historicalsource/zork3) (MIT, © 2025 Microsoft):
  i tre story file, verificati con SHA-256
- [dhepper/font8x8](https://github.com/dhepper/font8x8) (pubblico dominio): il font 8x8
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) v0.42 (John Törnblom, GPL-3.0)
- [ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate)
  (GPL-3.0): linker per app native, firma FSELF, `libc.prx` clean-room e
  packaging tramite [MkPFS](https://github.com/PSBrew/MkPFS)

## Requisiti (Ubuntu/Debian)

```sh
sudo apt install build-essential clang-18 lld-18 python3-venv unzip wget git
```

## Build

```sh
git clone https://github.com/M9k/Zork-I-II-III-PS5.git
cd Zork-I-II-III-PS5
make deps     # una volta: SDK, boilerplate, Zork I/II/III e font in ../deps
make          # -> output/FAKE99603.ffpfsc e output/FAKE99603/
make test     # test sull'host, anteprime in build/preview.png e build/picker.png
make play     # gioca a Zork I nel terminale (GAME=2 o GAME=3 per II e III)
make art      # ridisegna l'icona e le schede (scripts/make-art.py)
```

`make test` gioca una partita scriptata per ogni Zork (in Zork I con
combattimento contro il troll; in tutti e tre un save/restore, ognuno nel
suo file) e le confronta con `tests/walkthrough*.expected`, controlla ogni
parola dei menu nel dizionario di ciascun gioco, digita comandi nell'editor
di riga del terminale salvando lo schermo in `build/preview.png`, e disegna
la schermata di scelta in `build/picker.png` (verificando che il ridisegno
parziale coincida con quello completo).

## Release

Le release hanno come tag il `contentVersion` dell'app
(`sce_sys/param.json`), per esempio `01.000.001`, che sale a ogni release
così la console capisce quando una copia installata è vecchia. Ogni release
contiene la cartella dell'app come `zork-I-II-III-ps5-<versione>-FAKE99603.zip`
e la stessa app come `FAKE99603.ffpfsc`.

## Avvio sulla console

Copia `FAKE99603.ffpfsc` dove ShadowMountPlus cerca le
immagini (es. `/data/homebrew/` o la cartella `homebrew/` di una chiavetta
USB) e avvia ShadowMountPlus. Comparirà l'icona *Zork I-II-III*. In alternativa,
copia la cartella `output/FAKE99603/` in `/data/homebrew/FAKE99603/`.

## Note e limiti

- Provato sulla console: la schermata di scelta e Zork I, II e III. La
  versione con il solo Zork I era stata provata sul firmware 10.01 con
  tastiera USB, menu del controller, finestra di testo di sistema,
  salvataggi e comando `license`.
- Le tastiere USB si leggono con `libSceKeyboard` come fa
  [ProsperoStore](https://github.com/darkxex/ProsperoStore): il modulo
  (`0x0106`) viene caricato e inizializzato all'avvio, `sceKeyboardOpen`
  riceve un puntatore a un parametro azzerato (non `NULL`) e
  `sceKeyboardRead` riempie record di stato da 96 byte. La finestra di testo
  di sistema (`libSceImeDialog`, formato dei parametri dalla toolchain
  OpenOrbis per PS4) viene preparata allo stesso modo
  (`sceCommonDialogInitialize`, poi il modulo `0x0096`); l'SDK non ha lo
  stub di `libSceCommonDialog`, quindi la build collega uno stub solo per il
  linker da `app/stubs/`, che non finisce nell'app.
- I problemi finiscono in `/data/zork-I-II-III-ps5/log.txt`. Se una chiamata della
  tastiera o della finestra dovesse far crashare l'app, il lancio successivo
  la salta e lo segnala, e quello dopo riprova.
- Il convertitore del boilerplate (alla versione fissata) dispone male
  `.data.rel.ro` (dati const che contengono puntatori) e produce un eboot
  che la console non avvia. Il codice evita queste tabelle e
  `scripts/check-eboot.py` fa fallire la build se ne compare una.
- Le lettere accentate vengono scartate: il gioco capisce solo ASCII.
- I sorgenti ZIL non vengono ricompilati: la build usa gli story file
  distribuiti nelle stesse repository, compilati da Infocom da quei sorgenti.

## Licenza

Porting PS5 e interprete Z-machine di **M9k**. Il codice di questa
repository è GPL-3.0-or-later (vedi [LICENSE](LICENSE)).

Zork I è stato scritto da Marc Blank, Dave Lebling, Bruce Daniels e Tim
Anderson (Infocom, 1980), Zork II da Dave Lebling e Marc Blank (1981), Zork
III da Marc Blank e Dave Lebling (1982). Il loro codice sorgente è © 2025
Microsoft e distribuito con licenza MIT. L'app incorpora gli story file,
quindi ne riporta l'avviso: scrivendo `license` in un gioco compaiono i
crediti e la licenza MIT completa, e l'app include i file di licenza in
`assets/licenses/`. L'icona dell'app e le schede della schermata di scelta
sono disegni nostri, quindi l'intera app è ridistribuibile con queste
licenze. Vedi
[NOTICE.md](NOTICE.md) per tutti i componenti di terze parti.
