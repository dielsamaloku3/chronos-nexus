# Chronos Nexus

Chronos Nexus është një projekt në C++20 për lëndën **Dizajni dhe Analiza e Algoritmeve**. Ai planifikon dhe ekzekuton dërgesa resursesh ndërmjet planetëve, zgjedh infrastrukturë, parashikon mungesa dhe riparon vendimet e prekura kur galaktika ndryshon. Kombinon kërkimin në graf (Dijkstra, A* me pika referimi, kërkim Pareto), planifikimin greedy, programimin dinamik, rrjedhën me kosto minimale, Branch and Bound ekzakt, kalitjen e simuluar (simulated annealing), një algoritëm gjenetik dhe simulimin e drejtuar nga ngjarjet. Të gjithë algoritmet e optimizimit janë implementuar në këtë repo, pa ndonjë solver të jashtëm.

Ky README është raporti teknik. Formati i saktë i të dhënave është te [Formati i hyrjes dhe daljes](docs/INPUT_FORMAT.md) (anglisht), lidhja me temat e lëndës te [Course alignment](COURSE_ALIGNMENT.md), dhe matjet e papërpunuara te [docs/experiments](docs/experiments/README.md). Modeli përdor supozime të qarta thjeshtuese dhe nuk pretendon plan global optimal të qytetërimit.

## Përmbledhja

| Pyetja | Përgjigjja e shkurtër |
|---|---|
| Çka zgjidh? | Planifikon anije, rrugë dhe dërgesa resursesh për një qytetërim galaktik dhe e riparon planin kur ndodhin ngjarje (rrugë të bllokuara, anije të prishura, mungesa, koloni të reja). |
| Si e mat suksesin? | Me funksionin e qytetërimit `Q = 30S + 25R + 10E + 10C + 10X + 15J − penalitete` (mbijetesa, siguria e resurseve, rritja ekonomike, progresi shkencor, zgjerimi territorial, suksesi i misioneve), plus koha dhe memoria te `civilization_score` dhe `Score = αQ − βT − γM − δR` për gara. Peshat janë të arsyetuara me analizë ndjeshmërie. |
| Cilat algoritme? | Dijkstra, A* me pika referimi, kërkim Pareto, greedy i peshuar me Dijkstra të kundërt, rrjedhë me kosto minimale, DP (knapsack) dhe përafrim për infrastrukturën, Branch and Bound ekzakt, hill climbing, kalitje e simuluar, algoritëm gjenetik. |
| Me çfarë të dhënash? | Galaktika sintetike Small → Extreme dhe rrjeti real i fluturimeve OpenFlights nga Kaggle: 3,330 aeroporte, 37,273 lidhje, distanca reale nga koordinatat, me 21,748 ndërprerje. |
| Si zgjedh? | `--planner auto`: B&B ekzakt deri në 8 misione, hibrid (kërkim lokal mbi renditjet e greedy) deri në 2,000 misione, greedy përtej kësaj ose kur koha s'mjafton. |
| Sa i mirë është? | B&B jep optimumin e provuar (i verifikuar me enumerim të plotë deri n=8). Hibridi është gjithmonë ≥ greedy: +1.45 Q në Small, +0.20 në Medium. Kërkimi lokal gjen optimumin në 29–32 nga 35 instanca të vogla. |
| Sa shpejt? | Extreme (100,000 lokacione, 1,500,000 rrugë, 20,000 anije, 100,000 misione): 12.6 s dhe 882 MiB (basic), 25.7 s dhe 1,578 MiB (përmbajtje e plotë), me 96,151 misione të kryera. Riparimi inkremental është 4–7.5 herë më i shpejtë se riplanifikimi i plotë, pa humbje cilësie. |
| A është i besueshëm? | 19 grupe testesh plus teste integrimi në Linux dhe Windows (CI), test robustësie në galaktika të reja të gjeneruara, dhe çdo optimizim i performancës është kontrolluar të japë rezultate identike. |

## Përmbajtja

- [Përmbledhja](#përmbledhja)
- [Ndërtimi, testimi dhe ekzekutimi](#ndërtimi-testimi-dhe-ekzekutimi)
- [Problemi formal dhe supozimet](#problemi-formal-dhe-supozimet)
- [Arkitektura dhe strukturat e të dhënave](#arkitektura-dhe-strukturat-e-të-dhënave)
- [Dizajni i algoritmeve](#dizajni-i-algoritmeve)
- [Ekzekutimi dinamik dhe riparimi](#ekzekutimi-dinamik-dhe-riparimi)
- [Funksioni i plotë i qytetërimit](#funksioni-i-plotë-i-qytetërimit)
- [Pasiguria](#pasiguria)
- [Analiza e kompleksitetit](#analiza-e-kompleksitetit)
- [Teknikat e reduktimit dhe buxhetet](#teknikat-e-reduktimit-dhe-buxhetet)
- [Dalja dhe statistikat](#dalja-dhe-statistikat)
- [Krahasimet e algoritmeve (versioni aktual)](#krahasimet-e-algoritmeve-versioni-aktual)
- [Vlerësimi historik eksperimental](#vlerësimi-historik-eksperimental)
- [Kufizimet dhe përfundimi](#kufizimet-dhe-përfundimi)

## Ndërtimi, testimi dhe ekzekutimi

### Fillimi në Windows

Klikoni dy herë **Run-Chronos.cmd** në dosjen e projektit. Ai e kompajlon aplikacionin C++ kur duhet, gjeneron datasetin Extreme brenda projektit dhe shtyp rezultatet numerike në terminal. Ekzekutimi i parë përfshin edhe kohën e kompajlimit dhe të gjenerimit. Dritarja mbetet e hapur derisa të shtypni një tast.

Nevojitet një kompajler C++20. Lëshuesi përdor PowerShell 7 (`pwsh`) kur ekziston, përndryshe Windows PowerShell 5.1 që vjen me Windows. `g++` kërkohet në PATH ose te `C:/msys64/ucrt64/bin/g++.exe`. Nga PowerShell mund të zgjidhni rastin:

Nëse Windows thotë *"running scripts is disabled on this system"*, përdorni `.cmd` me të njëjtat argumente (p.sh. `.\Run-Chronos.cmd -Scenario Civilization`), ose `powershell -ExecutionPolicy Bypass -File .\Run-Chronos.ps1 -Scenario Civilization`. Të dyja e lejojnë skriptin vetëm për atë ekzekutim, pa ndryshuar cilësimet e sigurisë së Windows.

```powershell
./Run-Chronos.ps1                        # Extreme: 100,000 planetë, 1,500,000 rrugë, 100,000 misione
./Run-Chronos.ps1 -Scenario Small        # Shembull i shkurtër mësimor
./Run-Chronos.ps1 -Scenario KaggleFull   # Të gjitha 3,330 aeroportet, 37,273 rrugë unike
./Run-Chronos.ps1 -Scenario Civilization # Demo me ngjarje, parashikime dhe ndërtim
./Run-Chronos.ps1 -Content basic         # Vetëm ushqim, një klasë anijesh, pa ngjarje
```

Skenarët sintetikë (Small deri Extreme) përdorin si parazgjedhje përmbajtjen e plotë: shtatë resurse, anije të shpejta/të rënda/mjekësore, vrima krimbi (wormholes), objekte ndërtimi dhe çdo lloj ngjarjeje nga specifikimi. Lëshuesi ekzekuton edhe parashikimin e mungesave për 5 ditë dhe buxhetin e ndërtimit 2,000. `-Content basic` prodhon të dhënat e mëhershme vetëm me ushqim dhe një klasë anijesh. Shih [datasetet me përmbajtje të plotë](#datasetet-me-përmbajtje-të-plotë).

Extreme përdor 1,500,000 rrugë, 20,000 anije dhe 100,000 misione (specifikimi kërkon 1,000,000+ rrugë dhe 50,000+ misione). Të dhënat janë sintetike. KaggleFull përdor rrjetin real të fluturimeve OpenFlights (Kaggle) me distanca reale ndërmjet aeroporteve, 1,000 anije dhe 5,000 misione; shih [prejardhjen e rrjetit të plotë](datasets/kaggle-openflights-full/README.md). Nuk duhet shkarkuar asgjë: konvertimi i Kaggle është i përfshirë dhe të dhënat sintetike gjenerohen lokalisht me farën 42. Të dhënat e gjeneruara dhe raporti/plani i çdo ekzekutimi ruhen nën `work/`; lëshuesi shtyp shtigjet absolute. Daljet e build-it dhe `work/` përjashtohen nga Git.

Planifikuesi `auto` zgjedh metodën sipas madhësisë, buxhetit të kohës dhe kostos së matur të një vlerësimi (shih [meta-optimizimin](#kërkimi-hibrid-dhe-meta-optimizimi)). `-Budget quick` e kufizon kërkimin në 2 milionë nxjerrje nga radha dhe 10,000 kandidatë; buxheti i zgjeruar (parazgjedhje) lejon 16 milionë dhe 800,000. Të dy kanë kufi kooperativ planifikimi 20 sekonda, jo afat për të gjithë procesin. Për kufi të fortë kohe/memorie të procesit përdorni `tools/Run-Budgeted.ps1`.

[Validimi i lëshuesit dhe matjet e rrjetit të plotë](docs/experiments/launcher-validation.md) regjistrojnë ekzekutimin e verifikuar Extreme, kontrollet e importit dhe krahasimin e plotë Kaggle.

### Planifikimi selektiv i vetëdijshëm për stokun

`--planner selective --candidate-ships 8 --until-hours 240` shton një portofol të kufizuar: vlerëson një referencë "pa veprim", rendit punët sipas dobisë së misionit dhe deficitit të marrësit, pranon një nënbashkësi duke përdorur stokun e dhuruesit pasi rezervon konsumin e vet neto deri në horizont, pastaj ndërton një plan të realizueshëm me anije të afërta. Nëse mbetet buxhet, provohet edhe renditja e pakufizuar sipas prioritetit. Të gjithë kandidatët vlerësohen kundrejt **bashkësisë së plotë origjinale të misioneve**, kështu që refuzimi i punëve nuk i heq ato nga emëruesi. Ruhet plani me cilësinë më të lartë.

Kjo garanton vetëm një dysheme cilësie "pa veprim", jo se do ta mundë gjithmonë renditjen sipas afatit. Rezervat konservative të dhuruesve mund të përjashtojnë punë të dobishme. [Krahasimi i matur](docs/experiments/selective-summary.md) tregon cilësi më të mirë në Small/Large, një rënie të vogël në Medium dhe rezultatin "pa veprim" në Extreme: metoda nuk është gjithmonë më e mirë.

### Build dhe teste

Optimizuesi kërkon kompajler C++20. PowerShell 5.1 ose 7 ekzekuton lëshuesin dhe gjeneratorin e datasetit; skriptet e testeve të integrimit përdorin PowerShell. Python (pa asnjë librari shtesë) nevojitet vetëm për të rigjeneruar eksperimentet dhe figurat SVG.

Build-i i verifikuar në Windows përdor GCC 15.2.0:

```powershell
$env:Path='C:\msys64\ucrt64\bin;'+$env:Path
./tools/Build-And-Test.ps1 -Compiler C:/msys64/ucrt64/bin/g++.exe -BuildDirectory ./build
./build/chronos_nexus.exe --help
./build/chronos_nexus.exe --dataset ./examples/civilization --until-hours 48 --forecast-days 2 --react-to-events --construction-budget 20 --plan-output ./work/plan --report ./work/civilization.csv --summary
```

Më 6 dhjetor 2026, pas ndryshimeve të fundit (A* me pika referimi, kërkimi Pareto, rrjedha për parashikimin me kosto të plotë transporti, afatet robuste, mbërritjet e hershme, Branch and Bound për të dy objektivat, riplanifikimi i plotë si bazë krahasimi, kalitja e simuluar, algoritmi gjenetik, evidenca inkrementale e ngjarjeve, tabelat e kostos së brinjëve, pikëzimi i garës, grafi me vargje të dendura dhe ndarja e ekzekutuesit dhe e `main` në funksione), **të gjitha 19 suitat C++** dhe **5 skriptet e integrimit** kaluan me GCC 15.2 nën Windows PowerShell 5.1. Suita e mbikëqyrësit të buxhetit (`BudgetTest.ps1`) kontrollon citimin e argumenteve në PowerShell 7, prandaj kërkon `pwsh`; në PowerShell 5.1 `Build-And-Test.ps1` e raporton si të anashkaluar. Ajo kaloi në [validimin përfundimtar](docs/experiments/final-validation.md) më 26 nëntor 2026 dhe ekzekutohet në CI në Windows. `-SkipTests` ndërton vetëm aplikacionin.

**Robustësia në galaktika të reja.** `tests/Test-UnseenGalaxies.ps1` gjeneron 18 galaktika që programi nuk i ka parë kurrë, me farë që nuk përdoren në asnjë eksperiment ose akordim: katër topologjitë (unazë, rastësore, me qendra, e ndarë) × basic/full × dy farë në Small, plus dy galaktika Medium. Secila ekzekutohet me `--planner auto` dhe buxhet planifikimi 3 s. Testi kërkon që programi të mos dështojë, që planifikimi të mbetet brenda buxhetit, që Q dhe çdo komponent të jenë në kufijtë e tyre, që të simulohet i gjithë horizonti dhe që plani të shkruhet. Rezultati: 18/18 kaluan, Q nga 55.15 në 69.70, planifikimi më i gjatë 1.04 s.

Jepet edhe një definicion CMake. Workflow-i i GitHub Actions (`.github/workflows/ci.yml`) ndërton me CMake dhe ekzekuton suitat C++ dhe skriptet e integrimit (me `pwsh`) në Ubuntu, dhe `Build-And-Test.ps1` në Windows me PowerShell 7:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Problemi formal dhe supozimet

Le të jetë `G(t)=(V(t),E(t))` një multigraf i drejtuar dinamik. Kulmet janë planetë, koloni ose stacione. Rrugët kanë distancë, kohë, kosto karburanti, rrezik, kapacitet ngarkese, besueshmëri, disponueshmëri dhe një interval vonese. Anijet kanë vendndodhje, kapacitet ngarkese/karburanti, karburant aktual, shpejtësi, kohë disponueshmërie, besueshmëri, kosto operimi, bite aftësish dhe flotë. Lokacionet kanë popullsi, koordinata, teknologji, mbrojtje, rëndësi dhe stoqe të Food, Water, Energy, Fuel, Medicine, RareMinerals ose ConstructionMaterials.

Për misionin `m` zgjidhet të shumtën një anije `s`, nisja `t_m`, rrugët e afrimit dhe të ngarkuara `P_m`, dhe ngarkesa `q_m`. Për objektin `f` zgjidhet `y_f` binar. Kufizimet:

- Çdo punë e pranuar caktohet një herë. Renditja e anijes respekton mbërritjen e mëparshme, vendndodhjen dhe karburantin e përditësuar.
- Ngarkesa nxë në anije; karburanti kumulativ mbetet brenda karburantit; bitet e kërkuara të aftësive janë të pranishme.
- Mbërritja robuste (me vonesën më të keqe të rrugëve, shkallëzuar me `--robustness`) është brenda afatit. Shpejtësia e anijes pjesëton orët, jo karburantin ose distancën.
- Besueshmëria e anijes shumëzuar me besueshmëritë e të gjitha rrugëve plotëson pragun e misionit.
- Rezervimet e ngarkesës në çdo rrugë nxënë në kapacitetin e saj gjatë gjithë dritares së planifikimit.
- `sum(cost_f*y_f) <= constructionBudget`. Objektet e zgjedhura për një horizont të caktuar përfundojnë brenda tij.
- Stoku real hiqet në marrje (pickup). Vetëm mbërritja e suksesshme shton stok te marrësi, deri në kapacitet.

Koha është në orë simulimi, normat në njësi/ditë dhe koha e ndërtimit në ditë të plota. Rrugët janë të drejtuara; rrugët paralele kanë ID të veçanta. Koordinatat përshkruajnë lokacionet, nuk i përcaktojnë peshat. Vrima e krimbit është rrugë e shënuar; shembja dhe bllokada piratësh paraqiten si mosdisponueshmëri e rrugës, pa mekanikë luftimi. Anijet planifikohen individualisht; ID e flotës është përshkruese. Nuk ka rimbushje automatike karburanti.

Ndërmjet ngjarjeve `stock' = stock + (production-consumption)*deltaHours/24`. Konsumi i paplotësuar është `max(0,-stock')`; mbetja nga tejmbushja `max(0,stock'-capacity)`; stoku kufizohet në `[0,capacity]`. Konsumi është ekzogjen. Ngjarjet e popullsisë e shkallëzojnë konsumin me raportin e popullsisë së re/të vjetër. Kapaciteti i rrugës është buxhet i përbashkët i dritares, jo rrjedhë për orë.

Problemi i plotë zbërthehet sepse rrugëzimi, caktimi, renditja dhe zhvillimi së bashku janë kombinatorikë. Zgjedhja e objekteve përmban 0/1 knapsack; planifikimi i flotës përmban planifikim punësh me resurse të kufizuara; renditja e pakufizuar ka `M!` permutacione. Prandaj zgjidhësit ekzaktë të nënproblemeve mbështesin një heuristikë të kufizuar, jo një provë optimaliteti global.

## Arkitektura dhe strukturat e të dhënave

| Moduli | Përgjegjësia |
|---|---|
| `model.hpp`, `galaxy.hpp`, `src/galaxy.cpp` | Entitetet, listat e fqinjësisë, indekset e ID-ve, versionet e rrugëve, Dijkstra, A* (ALT) dhe kërkimi Pareto |
| `mission_scheduler.hpp`, `hybrid_planner.hpp` | Caktimi i realizueshëm, kërkimi i anijeve të afërta dhe kërkimi lokal |
| `shortage_missions.hpp`, `resource_response.hpp`, `urgent_replanning.hpp` | Parashikimet, furnizimi (rrjedhë me kosto minimale) dhe riparimi sipas urgjencës |
| `development_planner.hpp`, `src/optimization.cpp` | Ndërtimi ekzakt/i përafërt dhe alokimi i pavarur me rrjedhë |
| `delivery_execution.hpp`, headerat e ngjarjeve | Ekzekutimi i inventarit/flotës dhe reagimi dinamik. Klasa `DeliveryExecutor` ndan simulimin në faza: validimi dhe përgatitja, një funksion për çdo lloj ngjarjeje (`onWorldChange`, `onNetworkChange`, `onResourceChange`, `onConstruction`, `onResponse`, `onDeparture`/`onPickup`/`onArrival`), evidenca e përbashkët (`advanceStock`, `finish`, `dropPlan`, `repairWorld`) dhe mbyllja (`settle`) |
| `civilization_score.hpp`, `uncertainty.hpp`, `plan_export.hpp` | Pikëzimi i plotë, testet e robustësisë dhe eksporti i planit |
| `dataset.hpp`, `src/main.cpp` | Hyrja e validuar dhe orkestrimi nga rreshti i komandës. Klasa `DatasetRun` e ndan ekzekutimin në faza: `parseArguments`, `validate`, `load`, `planConstruction`, `planForecast`, `chooseAutoPlanner`, `plan`, `execute`, `stressTest`, `score`, `printSummary`, `writeReport`; demonstrimi pa argumente është `runDemonstration` |
| `tests`, `examples`, `tools`, `docs/experiments` | Testet e regresionit, demonstrimet dhe riprodhueshmëria |

**Grafi me vargje të dendura.** Hash map-et indeksojnë ID-të për kërkimet nga pjesa tjetër e programit. Brenda grafit, çdo lokacion dhe çdo rrugë ka edhe një indeks të dendur (sipas radhës së futjes): kërkimet punojnë mbi vargje brinjësh dalëse/hyrëse të indeksuara, kështu që cikli i brendshëm nuk bën asnjë hash. Gjendja e kërkimit (kostoja, paraardhësi, kufiri A*, frontet Pareto) ruhet në vargje të ripërdorshme me një "vulë gjenerate" për çdo element, kështu që një kërkim i ri fillon në O(1) në vend që të pastrojë O(V) memorie; kërkimet e mbivendosura (kërkim i nisur nga një callback) marrin hua një buffer të veçantë. Tabelat e pikave të referimit ruajnë 2x8 distancat e një lokacioni pranë njëra-tjetrës, kështu që një kufi lexon një ose dy linja cache. Në Large-full kjo e uli kohën e Dijkstra-s 1.8 herë dhe të A* 2.3 herë, me të njëjtat lokacione të vendosura dhe plane identike (shih [tabelën](#kërkimi-i-rrugës)).

Dijkstra përdor heap binar; BFS radhë; DFS stek eksplicit. Fqinjësia hyrëse dhe indeksi i anijeve sipas vendndodhjes mbështesin reduktimin e kandidatëve. Indekset e kundërta rrugë→mision gjejnë angazhimet e prekura. Një radhë me prioritet ngjarjesh rendit ndryshimet dhe fazat e udhëtimeve. Numrat e gjeneratës parandalojnë ekzekutimin e ngjarjeve të anuluara. Stoqet përparojnë me vonesë (lazy) vetëm në ngjarjet përkatëse dhe në horizont, jo duke skanuar çdo planet çdo orë.

## Dizajni i algoritmeve

### Rrugëzimi shumëobjektiv

Një brinjë ka koston skalare

`c(e)=wD*distance+wF*fuel+wT*time+wR*risk+wU*(1-reliability)`.

Peshat dhe termat janë jonegativë. Peshat standarde janë `(0.2,1,0.5,2,2)`; Medicine përdor `(0.1,0.1,3,3,5)`. Transporti mjekësor favorizon qëllimisht kohën/sigurinë, ndërsa ngarkesa e zakonshme i jep më shumë peshë karburantit. Këto janë zgjedhje dizajni të deklaruara, jo vlera të kalibruara tregu. Skalarizimi rendit shtigjet; kërkimi Pareto më poshtë trajton kufijtë që shuma e peshuar nuk mund t'i shprehë (afati dhe pragu i besueshmërisë).

```text
distance[source] = 0; push source
while radha jo bosh dhe buxheti lejon:
    nxirr elementin më të lirë; hidh elementet e vjetruara
    nëse destinacioni u vendos: rindërto shtegun
    për brinjët dalëse të disponueshme me kapacitet të mjaftueshëm:
        relakso fundin me koston e peshuar jonegative
kthe "pa shteg" nëse s'arrihet ose ndërpritet
```

**Korrektësia:** induksion mbi kulmet e vendosura. Një shteg më i lirë drejt kulmit të radhës do të kalonte nga një paraardhës i vendosur më herët dhe do ta kishte relaksuar tashmë. Kërkimet e ndërprera nuk kthejnë shteg provizor.

#### A* me kufij nga pikat e referimit (ALT)

`--route-search landmarks|astar|dijkstra|auto` zgjedh kërkimin pikë-më-pikë. A* e rendit radhën sipas `g(v)+h(v)`, ku `h` është më i madhi nga dy kufij të poshtëm të kostos së mbetur:

- **Euklidian:** `h(v)=rho*|v-t|`, me `rho=min_e c(e)/|e|` mbi rrugët me gjatësi pozitive. Çdo rrugë kushton të paktën `rho` herë gjatësinë e vet dhe gjatësia e shtegut është të paktën distanca në vijë të drejtë, kështu që `h` nuk e mbivlerëson. Një vrimë krimbi e lirë e bën `rho` shumë të vogël, prandaj ky kufi është i dobët në të dhënat sintetike.
- **Pikat e referimit:** 8 pika referimi zgjidhen me përzgjedhjen "pika më e largët"; për secilën, një Dijkstra përpara dhe një prapa ruajnë `d(L,v)` dhe `d(v,L)` mbi të gjitha rrugët. Mosbarazimi i trekëndëshit jep `d(v,t) >= max(d(v,L)-d(t,L), d(L,t)-d(L,v))`.

```text
h(v) = max(rho*|v-t|, max mbi pikat L të {d(v,L)-d(t,L), d(L,t)-d(L,v)})
A*: nxirr g+h më të vogël; ndalo kur del t; relakso si Dijkstra
```

**Korrektësia.** Të dy kufijtë janë konsistentë (`h(u) <= c(u,v)+h(v)` nga mosbarazimi i trekëndëshit), dhe maksimumi i kufijve konsistentë është konsistent, kështu që herën e parë që del `t` kostoja e tij është optimale. Tabelat llogariten mbi të gjitha rrugët, kështu që mbeten kufij të poshtëm kur rrugët janë të padisponueshme ose filtrohen nga kapaciteti i mbetur. Shtrenjtimi i një rruge i lë të vlefshme; një rrugë më e lirë ose e re i hedh tabelat, të cilat rindërtohen në pyetjen e radhës. Një test i rastësishëm kontrollon kosto të barabarta me Dijkstra.

**Kostoja.** Ndërtimi i tabelave kushton `2*8` Dijkstra të plota për çdo vektor peshash, `O(16*Dg)` kohë dhe `O(16V)` hapësirë. Rregulli `auto` i ndërton vetëm deri në 20,000 lokacione; përtej kësaj mban Dijkstra.

#### Kërkimi Pareto me kufizime (riparimi i kufizimeve)

Shtegu skalar më i lirë mund ta humbasë afatin ose pragun e besueshmërisë, ndërsa një shteg pak më i shtrenjtë i plotëson të dy. Kur as anija më e shpejtë dhe plotësisht e besueshme që nis nga origjina nuk mund ta përdorë shtegun e ngarkuar më të lirë, planifikuesi thërret `constrainedRoute`. Ai zgjidh problemin e shtegut më të shkurtër me resurse të kufizuara (NP-i vështirë në përgjithësi) me vendosje etiketash:

```text
nëse shtegu skalar më i lirë plotëson të dy kufijtë: ktheje      // tashmë optimal
hoursToGo, costToGo = Dijkstra e kundërt nga t (orë, kosto e peshuar)
shto etiketën (kosto 0, orë robuste 0, besueshmëri 1) te s
nxirr etiketën me kosto + costToGo më të vogël:
    nëse është te t: ktheje shtegun
    për çdo rrugë të përdorshme: etiketë e re (kosto+c, orë+orëRobuste, bes*r)
        hidhe nëse orë + hoursToGo > kufiri ose bes < pragu
        hidhe nëse një etiketë ekzistuese në atë lokacion s'është më e keqe në asnjë nga të tre
        hiq etiketat që i dominon; nëse lokacioni ka cap etiketa,
        largo më të shtrenjtën (vendos truncated)
```

**Korrektësia.** Kufizimet vetëm heqin shtigje, kështu që një optimum skalar i realizueshëm është edhe optimumi me kufizime. Përndryshe, një etiketë e dominuar nuk mund të zgjatet në shteg më të mirë se dominuesi i saj, dhe `hoursToGo` është kufi i poshtëm, kështu që krasitja ruan çdo shteg që mund të jetë optimal. `costToGo` është kufi konsistent, kështu që etiketa e parë që del te destinacioni është shtegu më i lirë i realizueshëm. Një test me forcë brutale mbi të gjitha shtigjet e thjeshta e kontrollon këtë. Me më shumë se `--pareto-labels` (parazgjedhje 32) etiketa të padominuara në një lokacion, kërkimi largon etiketa dhe bëhet heuristikë; rezultati raporton `truncated`.

**Kostoja.** Rasti më i keq ka eksponencialisht shumë etiketa të padominuara; kufiri e kufizon në `O(cap*(V+E)*log(cap*E))` kohë dhe `O(cap*V)` hapësirë, plus dy Dijkstra të kundërta. Në planifikues çdo kërkim Pareto merr nënbuxhetin e vet prej të shumtën 8 pjesësh të drejta të buxhetit të nyjeve (nyjet e mbetura / misionet e mbetura); kur e mbaron, riparimi thjesht dështon (`pareto_abandoned`). Pa këtë, në Extreme 15 kërkime Pareto harxhonin rreth gjysmën e buxhetit prej 16M dhe nuk riparonin asnjë mision.

### Planifikimi greedy dhe metoda e modifikuar e anijeve të afërta

Planifikimi bazë i rendit punët sipas afatit më të hershëm, pastaj prioritetit më të lartë. Kontrollon rrugët e afrimit dhe të ngarkuara, disponueshmërinë, kapacitetin, aftësitë, karburantin, afatin dhe besueshmërinë; zgjedh anijen e realizueshme me koston minimale rrugë+operim; dhe përditëson rezervimet dhe gjendjen e anijes. Rrugët e ngarkuara ruhen (cache) për çdo shpejtësi të veçantë brenda një misioni. Insertion sort trajton radhët deri në 32; merge sort radhët më të mëdha. Në variantin me të gjitha anijet, rruga e ngarkuar llogaritet para afrimit dhe anijet që dështojnë vetëm prej saj (karburant, afat robust, besueshmëri, kapacitet) nuk kushtojnë asnjë kërkim afrimi; kontrollet janë të domosdoshme për kontrollin e plotë, kështu që anija e zgjedhur mbetet e njëjta (në Small-full kjo uli lokacionet e vendosura nga 23k në 15k).

Modifikimi i parë ishte `--candidate-ships K` me BFS të kundërt nga origjina e ngarkesës (deri në K anije, maksimumi 4,096 lokacione). Ky variant me numër hapash mbetet si `--nearby-search bfs`; parazgjedhja është versioni i peshuar më poshtë.

### Kërkimi i peshuar i anijeve të afërta me Dijkstra të kundërt dhe regjistër stoku (parazgjedhje)

Dy dobësi të variantit BFS u matën në Extreme: numri i hapave nuk është kosto e peshuar, dhe secila nga K anijet kërkonte Dijkstra-n e vet përpara. Gjithashtu planifikuesi i injoronte inventarët, kështu që 3,474 nga 41,067 caktime në Extreme dështuan gjatë ekzekutimit. Planifikuesi parazgjedhur (`--nearby-search dijkstra`) ndryshon tre gjëra:

1. **Rruga e ngarkuar e përbashkët e para.** Rruga origjinë→destinacion e filtruar sipas kapacitetit llogaritet një herë për mision. Nëse nuk ekziston, asnjë anije s'mund të ndihmojë, sepse filtrimi i kapacitetit nuk varet nga peshat e anijes; misioni refuzohet pa asnjë kërkim anijesh.
2. **Një Dijkstra e kundërt për mision.** Dijkstra niset nga origjina e ngarkesës mbi rrugët *hyrëse*, kështu që lokacionet vendosen sipas kostos jo-zbritëse drejt origjinës. Çdo lokacion i vendosur raporton anijet e veta. Një anije mbahet vetëm nëse kalon testin e plotë (disponueshmëri, aftësi, ngarkesë, karburant për të dyja pjesët, afat robust, besueshmëri dhe regjistri i stokut). Kërkimi ndalon pas K anijeve të përdorshme. Shtigjet e afrimit lexohen nga e njëjta pemë, kështu që K+1 kërkime përpara bëhen një. Nënpemët, orët e të cilave e tejkalojnë tashmë `(afati-tani)*shpejtësiaMax` minus rrugën e ngarkuar, krasiten.
3. **Regjistër konservativ stoku.** Marrjet dhe dorëzimet e pranuara regjistrohen për lokacion dhe resurs. Një marrje në kohën t pranohet vetëm nëse `g(u) - sum(marrjet <= u) >= 1e-6` për çdo kohë marrjeje të angazhuar `u >= t`, ku `g(u)=min(capacity, stored+net*u)` kur net >= 0 dhe `stored+net*u` përndryshe. Një dorëzim pranohet vetëm nëse nuk e tejkalon kapacitetin në asnjë dorëzim të mëvonshëm.

Ndarja e drejtë e mban buxhetin të dobishëm në radhë të mëdha: çdo mision mund të harxhojë buxhetin e mbetur të nyjeve pjesëtuar me misionet e mbetura pasi ka një anije të përdorshme, dhe heq dorë pas dy pjesësh pa asnjë. K zvogëlohet në `kontrolle kandidatësh të mbetura / misione të mbetura` (të paktën 1).

```text
për misionin sipas afatit/prioritetit:
    loaded = Dijkstra(origjina -> destinacioni, kapaciteti i mbetur >= ngarkesa)
    nëse loaded mungon: e paplanifikuar; vazhdo
    K' = min(K, max(1, kandidatëMbetur / misioneMbetur))
    Dijkstra e kundërt nga origjina, krasit orët > kufiri:
        kur vendoset(lokacion, orë, karburant, besueshmëri):
            për anijen në lokacion që kalon testin e plotë dhe regjistrin:
                mbaje me shtegun e pemës; ndalo nëse K' u mbajtën ose pjesa u harxhua
    zgjidh anijen më të lirë; rezervo kapacitetin dhe regjistrin
```

**Korrektësia.** Kërkimi i kundërt është Dijkstra në grafin e transpozuar me të njëjtat pesha jonegative, kështu që shtegu i pemës së një lokacioni të vendosur është shteg me kosto minimale drejt origjinës; një test i rastësishëm e kontrollon. Krasitja sipas orëve është e sigurt: orët vetëm rriten përgjatë shtegut. **Regjistri nuk e nënvlerëson rrezikun:** prodhimi vetëm e rrit stokun dhe kufizimi në zero vetëm e rrit atë, kështu që kufiri i burimit është kufi i poshtëm; simetrikisht kufiri i destinacionit është kufi i sipërm. Çdo angazhim i mëvonshëm rikontrollohet. Kur asnjë ngjarje nuk i ndryshon normat, caktimet e pranuara nuk dështojnë në marrje ose dorëzim (0 dështime në çdo ekzekutim të krahasimit).

**Kufizimet.** Regjistri është konservativ. Renditja e peshuar është ekzakte vetëm për anijet me shpejtësinë referencë (1.0); për shpejtësi të tjera shtegu rivlerësohet saktë, por mund të mos jetë më i liri i tyre. Rregulli i ndarjes së drejtë është heuristikë pa raport përafrimi.

**Kompleksiteti.** Me `Vm`/`Em` lokacionet/rrugët që arrijnë kërkimet e një misioni, kostoja për mision është `O((Vm+Em) log(Vm+Em))` plus `O(K*(P+Lq))` për leximin e shtigjeve dhe kontrollet e regjistrit.

### Alokimi dhe parashikimi i mungesave

Me norma konstante, koha e shterimit është `stored/(consumption-production)` ditë kur konsumi e tejkalon prodhimin, përndryshe pafundësi. Parashikimi fillestar përdor `stored+(production-consumption)*horizonDays`. Prioriteti/rëndësia e punëve të gjeneruara shumëzon rëndësinë strategjike të marrësit me rëndësinë e resursit.

Reagimi ndaj ngjarjeve përpunon pranimet në pritje sipas radhës së mbërritjes, zbret ngarkesat dalëse të pamarra dhe ruan kapacitetin e rezervuar. Përdor anije të lira dhe krijon të shumtën një dërgesë shtesë të realizueshme për çdo stok të shënjestruar. Është konservativ: nuk garanton mbulimin e çdo mungese të parandalueshme.

#### Furnizimi i parashikuar si rrjedhë me kosto minimale (parazgjedhje)

`--forecast-allocation flow` i kthen mungesat e parashikuara të çdo resursi në një problem transporti dhe e zgjidh me rrjedhë me kosto minimale (shtigje më të shkurtra të njëpasnjëshme me SPFA, sepse brinjët e kundërta reziduale kanë kosto negative):

```text
burimi -> dhuruesi d      kapaciteti: stoku i tepërt i d (ruan konsumin neto të d për horizontin)
dhuruesi d -> mungesa s   kapaciteti: min(tepricë, ngushtica e shtegut)
                          kostoja: kostoja e peshuar e shtegut (distancë, karburant, kohë, rrezik, pasiguri)
mungesa s -> gryka        kapaciteti: njësitë që mungojnë te s (jo më shumë se depoja), kostoja: K*(rëndësiaMax - rëndësia(s))
```

Kjo është formula e specifikimit **kosto transporti + penalitet mungese + rrezik + mbetje**: kostoja e brinjës së dhuruesit përmban transportin dhe rrezikun (profili standard i misioneve; ilaçet përdorin profilin emergjent që i jep peshë më të madhe kohës dhe rrezikut), brinja e grykës është penaliteti i mungesës, dhe kapaciteti i grykës, i kufizuar te depoja e marrësit, nuk lejon dërgesa që do të bëheshin mbetje. Brinjët e dhuruesve vijnë nga një Dijkstra e kundërt për çdo mungesë me të njëjtat pesha (krasitje sipas afatit në orë, të shumtën 16 dhurues). Kostot e brinjëve normalizohen në `[0,1)` dhe `K=1000`, kështu që mbulimi i një mungese më të rëndësishme fiton gjithmonë mbi një shteg më të lirë. Çdo njësi kalon saktësisht një brinjë drejt grykës, kështu që mes rrjedhave maksimale zgjidhësi minimizon koston e transportit dhe rrezikut plus `K` herë rëndësinë e pambuluar.

**Qëndrueshmëria numerike.** Me kosto të mëdha (para normalizimit `K` arrinte `10^8`), gabimet e rrumbullakimit krijonin cikle negative shumë të vogla në grafin rezidual dhe SPFA nuk ndalonte (Medium-full ngecte). Tani toleranca e distancës është relative ndaj madhësisë së kostove dhe një nyje e përmirësuar më shumë se `V` herë nuk relaksohet më (mbrojtje nga ciklet negative). Dërgon sa më shumë dhe ia jep stokun e kontestuar mungesave më të rëndësishme. Rregulli greedy (`--forecast-allocation greedy`) merr një dhurues për mungesë sipas urgjencës: nuk mund ta ndajë një mungesë mes dhuruesve dhe mungesa e parë mund të marrë stokun që i duhej një më të rëndësishme.

**Korrektësia.** Shtigjet më të shkurtra të njëpasnjëshme e mbajnë grafin rezidual pa cikle negative, kështu që rezultati është rrjedhë maksimale me kosto minimale mbi brinjët kandidate (16 dhurues për mungesë), jo mbi të gjithë dhuruesit. **Kostoja:** rrjeti ka `D+Z+2` nyje dhe `O(16Z)` brinjë; augmentimet SPFA kushtojnë `O(A*(D+Z)*16Z)`, plus Z kërkime të kufizuara.

Alokuesi i pavarur i rrugëve (`allocateResource`) optimizon rrjedhë të pjesëtueshme të një resursi mbi rrugët dhe testohet veçmas.

### Infrastruktura: programim dinamik dhe përafrim

Vlera e një objekti është shuma e fitimeve në resurse, popullsi, energji, rëndësi strategjike, teknologji dhe mbrojtje (pesha të barabarta, zgjedhje ilustruese e deklaruar).

Rekurrenca është `DP_i[b]=max(DP_(i-1)[b], value_i+DP_(i-1)[b-cost_i])` kur është e përballueshme. Përditësimet me buxhet zbritës parandalojnë ripërdorimin; bitet "merr" rindërtojnë zgjedhjet. Invarianti që rreshti i përmban vlerën më të mirë nga i objektet e para provon saktësinë për modelin aditiv 0/1.

Deri në pesë milionë qeliza objekt/buxhet përdoret DP ekzakte; një tabelë e vlerësuar mbi 256 MiB refuzohet. Rastet më të mëdha marrin më të mirën nga paketimi sipas dendësisë dhe objekti i vetëm më i mirë i përballueshëm. Kufiri i sipërm fraksional është të shumtën prefiksi i dendësisë plus objekti tjetër; paketimi e përmban prefiksin dhe objekti më i mirë i vetëm është të paktën objekti tjetër, kështu që maksimumi i tyre arrin të paktën gjysmën e optimumit për knapsack 0/1 aditiv jonegativ. Kjo garanci nuk vlen për cilësinë totale të qytetërimit.

### Kërkimi hibrid dhe meta-optimizimi

Kërkimi hibrid është ndërtim greedy, pastaj kalitje e simuluar mbi renditjet e misioneve, me riparim të kufizimeve nga planifikuesi. Fillon me renditjen greedy sipas afatit, provon një farë sipas prioritetit/rëndësisë, pastaj alternon lëvizjet "ndërro" (swap) dhe "zhvendos" (relocate). Çdo propozim rindërtohet nga planifikuesi që kontrollon realizueshmërinë dhe vlerësohet me ekzekutim deterministik. Një renditje më e keqe pranohet me probabilitet `exp(delta/T)`, dhe T ftohet gjeometrikisht nga 0.05 në 0.0005. `--metaheuristic hill-climbing` pranon vetëm përmirësime. Permutacionet e përsëritura eliminohen.

```text
best = current = feasible_greedy(renditja_sipas_afatit)
sa kohë buxhetet e vlerësimeve/provave lejojnë:
    order = fara e prioritetit, ose swap/relocate në renditjen aktuale
    anashkalo renditjet e vlerësuara më parë
    candidate = feasible_greedy(order); q = execute_and_score(candidate)
    T = T0 * (Tf/T0)^(vlerësime/buxhet)
    nëse q > score(current) ose random() < exp((q - score(current))/T): current = candidate
    nëse q > score(best): best = candidate
kthe best
```

Ecja mund të kalojë në renditje më të këqija për t'u larguar nga optimumet lokale, por `best` ndryshon vetëm me përmirësim strikt: kjo provon cilësi jo-zbritëse të gjendjes së njohur, jo optimalitet global. Temperaturat u akorduan në Small.

**Shtresa e meta-optimizimit (`--planner auto`).** Zgjedh algoritmin nga një model kostoje, jo vetëm nga madhësia:

| Kushti | Zgjedhja | Pse |
|---|---|---|
| ≤ 8 misione (të dy objektivat) | `exact` (Branch and Bound) | Optimumi i provuar gjendet në më pak se 1 s (tabela e B&B më poshtë) |
| > 2,000 misione, > 20,000 rrugë ose pa kohë kërkimi | `greedy` me kërkim të peshuar të anijeve të afërta, K=4 (K=2 nga 10,000 misione) | Një vlerësim i vetëm kushton sekonda |
| përndryshe | një **vlerësim provë** mat koston `t` të një planifikimi+ekzekutimi; nëse `--search-ms / t ≥ 4`, `hybrid` me `min(vlerësime, buxhet/t)` vlerësime, ndryshe `greedy` | Kërkimi lokal ia vlen vetëm kur buxheti paguan disa vlerësime |
| hibrid me ≥ 100 vlerësime | kalitje e simuluar, ndryshe hill climbing (algoritmi gjenetik vetëm me `--metaheuristic genetic`) | Matjet: me 40 vlerësime metodat janë praktikisht të barabarta; me 150, kalitja fiton në datasetet unazë (topologjia parazgjedhur); GA fiton në 4 nga 8 raste, por me shpërndarje më të madhe |

Rrugëzimi ndjek të njëjtën ide: `auto` përdor A* me pika referimi deri në 20,000 lokacione dhe Dijkstra përtej. Furnizimi i parashikuar përdor rrjedhën me kosto minimale, rrugët e ngarkuara të parealizueshme kalojnë te kërkimi Pareto, dhe pasiguria hyn përmes mbërritjes robuste (`--robustness`). Programi e shtyp arsyen e zgjedhjes (`Auto: one evaluation 64.2 ms, budget fits 77: hybrid with 12 evaluations, hill climbing`). Është meta-optimizim me rregulla dhe matje, jo optimizim i mësuar.

### Branch and Bound ekzakt për instanca të vogla

`--planner exact` (dhe `include/chronos/exact_planner.hpp`) gjen **renditjen optimale të misioneve**: kërkon në të gjitha `M!` renditjet që dekodohen nga i njëjti planifikues greedy (që kontrollon realizueshmërinë) dhe vlerësohen me ekzekutim, pra në të njëjtën hapësirë ku kërkojnë hill climbing dhe kalitja e simuluar. Kështu matet sa larg optimumit mbeten heuristikat.

```text
incumbent = vlerëso(renditja sipas afatit)            // baza greedy
BB(prefiksi):
    nëse prefiksi është i plotë: vlerëso dhe përditëso incumbent; kthehu
    plani_p = dekodo(prefiksi)                          // caktimet e prefiksit nuk varen nga vazhdimi
    nëse gjendja(prefiksi, plani_p) është parë më parë: kthehu      // dominim
    nëse UB(prefiksi) ≤ incumbent: kthehu                          // kufiri
    për çdo mision të pavendosur m (sipas afatit): BB(prefiksi + m)
```

- **Kufiri i sipërm.** Një mision i prefiksit që dekoderi nuk e caktoi humbet për çdo vazhdim. UB supozon që të gjithë misionet e tjera përfundojnë me ngarkesë të plotë, dhe zbret vetëm penalitetet që prefiksi i ka tashmë: `UB = 100*(0.65*(W-Wh)/W + 0.35*(R-Rh)/R) - 20*max(0, Up - Rmbetur)/R - termat e karburantit, kostos dhe rrezikut të prefiksit`. Është kufi i vlefshëm sepse përfundimi ⊆ caktimit, çdo njësi e dorëzuar parandalon të shumtën një njësi konsumi të paplotësuar, dhe shtimi i misioneve nuk e ul kurrë karburantin, koston ose rrezikun.
- **Objektivi i qytetërimit.** Me `--objective civilization` (parazgjedhja) B&B maksimizon cilësinë e plotë `Q = 30S + 25R + 10E + 10C + 10X + 15J - penalitetet`. Mbijetesa, siguria e resurseve, ekonomia, shkenca dhe zgjerimi mund të lëvizin në të dy drejtimet kur shtohen misione (p.sh. rritja e popullsisë rrit kërkesën), prandaj kufiri u jep vlerën maksimale 1 dhe mban vetëm atë që është e sigurt: dobinë e humbur të misioneve në `J` dhe penalitetet e transportit, karburantit dhe rrezikut që prefiksi i ka tashmë: `UB = 85 + 15*(W-Wh)/W - penalitetet e prefiksit`. Ky kufi është më i dobët, por dominimi (më poshtë) është ekzakt për çdo objektiv dhe bën pjesën më të madhe të krasitjes. `exact_test` e verifikon edhe këtë objektiv me enumerimin e plotë.
- **Dominimi (memoizimi).** Gjendja e dekoderit pas një prefiksi (pozicionet dhe kohët e anijeve, kapaciteti i rrugëve, regjistri i stokut) përcaktohet plotësisht nga caktimet. Dy prefikse me të njëjtën bashkësi misionesh dhe të njëjtat caktime japin të njëjtin plan për çdo vazhdim, prandaj zgjerohet vetëm i pari. Me pak anije, shumë renditje të misioneve të pavarura japin të njëjtat caktime: në n=8 B&B vlerëson mesatarisht 95 renditje të plota në vend të 40,320.
- **Korrektësia.** Me krasitje të sakta, B&B kthen optimumin e enumerimit të plotë. Testi `exact_test` e krahason me enumerimin e plotë në 12 instanca të rastësishme për secilin objektiv, dhe `exact_benchmark` në 25 instanca nga Small (n=4–8); të gjitha përputhen.
- **Kompleksiteti.** Rasti më i keq `O(M! * M * S)`, ku S është kostoja e një dekodimi. Kufijtë `nodeLimit` dhe koha e ndalojnë kërkimin; atëherë `optimal=false` dhe kthehet më e mira e gjetur, që nuk është kurrë më e keqe se greedy.

### Komponentët NP-të vështirë dhe pse përdoren heuristika

| Komponenti | Vështirësia | Çfarë bën sistemi | Garancia |
|---|---|---|---|
| Planifikimi i flotës me afate, kapacitet dhe renditje | Përmban job-shop / rrugëzim automjetesh me dritare kohore (NP-i vështirë) | Ndërtim greedy + kalitje e simuluar mbi renditjet | Çdo plan i realizueshëm; pa optimalitet |
| Zgjedhja e objekteve nën buxhet | 0/1 knapsack (NP-i vështirë, pseudo-polinomial) | DP ekzakte deri në 5M qeliza, përndryshe 1/2-përafrim | Ekzakt ose të paktën gjysma e optimumit |
| Rruga me afat dhe prag besueshmërie | Shtegu më i shkurtër me resurse të kufizuara (NP-i vështirë) | Etiketa Pareto me dominim, kufij dhe kufi etiketash | Ekzakt përveç kur `truncated` |
| Renditja e M misioneve | `M!` permutacione | Branch and Bound ekzakt deri në ~10 misione; përtej, renditje sipas afatit dhe kërkim lokal i kufizuar | Optimum i provuar (B&B) ose inkumbent jo-zbritës |
| Furnizimi i mungesave | Polinomial (rrjedhë me kosto minimale) mbi brinjët kandidate | Shtigje më të shkurtra të njëpasnjëshme | Optimal për brinjët kandidate |

Një metodë ekzakte për rreshtin e parë do të numëronte caktime dhe renditje që rriten si `S^M * M!`. Branch and Bound me kufi dhe dominim e zgjidh saktë hapësirën e renditjeve deri në rreth 10 misione (n=10 në 2.8 s), por Small (50 misione, 10 anije) është shumë përtej çdo kërkimi shterues. Prandaj sistemi përdor algoritme ekzakte për pjesët polinomiale (shtigjet më të shkurtra, rrjedha, DP) dhe për instancat e vogla (B&B), dhe heuristika të kufizuara për bërthamën kombinatorike të instancave të mëdha. B&B shërben edhe si referencë: tregon sa larg optimumit mbeten heuristikat.

**Algoritmi gjenetik dhe kërkimi dydrejtimësh.** Specifikimi jep algoritmin gjenetik si shembull për planifikimin e misioneve. Ai është implementuar (`--metaheuristic genetic`, [krahasimi](#kalitja-e-simuluar-hill-climbing-dhe-algoritmi-gjenetik)) dhe matet kundër kalitjes dhe hill climbing me të njëjtin buxhet: fiton në gjysmën e rasteve, por është më i paqëndrueshëm, sepse një vlerësim në Medium kushton 64–150 ms dhe në Large sekonda, kështu që popullata mbetet e vogël (4–16) dhe gjeneratat të pakta. Prandaj `auto` përdor kalitjen ose hill climbing. Kërkimi dydrejtimësh ul nyjet e një pyetjeje pikë-më-pikë, por planifikuesi përdor kryesisht pemë të kundërta një-te-shumë (një Dijkstra e kundërt për mision gjen të gjitha anijet kandidate), ku kërkimi dydrejtimësh nuk ndihmon; për pyetjet pikë-më-pikë A* me pika referimi tashmë ul nyjet e vendosura me 36–47%.

### Planifikimi fillestar i kufizuar i mungesave

Për më shumë se 1,000 planetë, CLI ndërton indeks fqinjësie të kundërt dhe shqyrton deri në 16 dhurues të afërt për çdo stok të kërcënuar. Një buxhet i veçantë kooperativ (200,000 nxjerrje / 10,000 dhurues / dy sekonda) e kufizon këtë kërkim. Parashikimet mbeten të plota; misionet parandaluese mund të jenë të pjesshme. Raporti tregon numëruesit dhe arsyen e ndalimit (`forecast_search_nodes`, `forecast_candidates`, `forecast_stop`).

## Ekzekutimi dinamik dhe riparimi

Ndryshimet në kohë përfshijnë bllokim/rikthim/rrezik të rrugëve, prodhim/konsum, mosdisponueshmëri të përkohshme të resurseve, popullsi, koloni/rrugë/misione të reja, shkatërrim dhe defekt mekanik të anijeve. [Shembulli i qytetërimit](examples/civilization) i kombinon me kufizime aftësish dhe ndërtim.

Ndryshimet e rrugëve përdorin varësitë e kundërta për të gjetur punët në pritje të prekura, pastaj anulojnë angazhimet e mëvonshme të së njëjtës anije, sepse supozimet e vendndodhjes/karburantit mund të varen nga plani i anuluar. Fluturimet e nisura janë atomike ndaj ndryshimeve të rrugëve. Caktimet e paprekura ruajnë anijet, rrugët, kohët dhe kapacitetin. Një pamje e stokut/flotës aktuale ushqen riparimin sipas urgjencës, renditur sipas më të hershmes nga afati dhe shterimi i parashikuar. Gjeneratat e vjetra nuk mund të dorëzojnë ngarkesë të dyfishtë.

Defekti i anijes ndërpret misionin aktiv dhe humbet ngarkesën; punët në pritje provohen në anijet e tjera. Shkatërrimi është i pakthyeshëm. Misionet e reja futen vetëm kur lëshohen. Me `--react-to-events`, ndryshimet e popullsisë/kolonive/normave dhe rihapja e resurseve mund të nxisin furnizim parandalues. Karantina e mban stokun mënjanë dhe ndalon prodhimin/aksesin ndërsa kërkesa vazhdon.

| Ndryshimi | Vendimet që rillogariten | Vendimet që ruhen | Struktura mbështetëse | Kostoja për ngjarje |
|---|---|---|---|---|
| Rrugë e bllokuar, e rikthyer ose më e rrezikshme | Planet në pritje që e përdorin rrugën dhe planet e mëvonshme të të njëjtave anije | Të gjitha planet e tjera, rrugët, kohët dhe kapaciteti | Indeks i kundërt rrugë→mision; versione rrugësh | `O(k*(K*share))` për k punë të prekura, plus skanime `O(M+S)`; pa skanim kur asnjë plan s'e përdor rrugën |
| Anije e shkatërruar ose me defekt | Punët aktive dhe në pritje të asaj anijeje | Planet e anijeve të tjera | Lista e udhëtimeve për anije | Si më lart |
| Prodhim, konsum, popullsi, karantinë | Një dorëzim shtesë për atë stok, nëse parashikohet mungesë | Të gjitha planet | Evolucion lazy i stokut; rifreskim sipas nevojës i shënjestrës dhe dhuruesve | `O(16*Dg)` kërkim i kundërt plus `O(M)` skanim angazhimesh |
| Mision ose koloni e re | Vetëm misioni i ri | Të gjitha planet | Kopje e përbashkët planifikimi e galaktikës | Një kërkim i peshuar i anijeve të afërta |

Riparimet dhe reagimet ripërdorin një kopje planifikimi të galaktikës që pasqyron çdo ndryshim topologjie; vetëm elementet e stokut që lexohen sillen në kohën aktuale, kështu që asnjë ngjarje nuk kopjon gjithë galaktikën. Me më shumë se 64 anije të lira, riparimi përdor kërkimin e peshuar me K=8.

**Riplanifikimi inkremental kundër rillogaritjes së plotë.** Parazgjedhja (`--replan incremental`) riplanifikon vetëm planet e prekura sipas tabelës më lart. `--replan full` është baza e krahasimit: pas çdo ngjarjeje rruge anulon **të gjitha** planet në pritje dhe i riplanifikon nga gjendja aktuale, edhe me anijet që janë në fluturim (nga destinacioni i tyre, pasi mbërrijnë). Krahasimi i matur është te [riplanifikimi](#riplanifikimi-inkremental-kundër-rillogaritjes-së-plotë).

## Funksioni i plotë i qytetërimit

Objektivi parazgjedhur i CLI është `civilization`; `--objective operational` ruan pikëzimin historik logjistik. Le të jetë `b(x,a)=x/(a+x)` dhe `D=max(1,shuma e ngarkesave të kërkuara)`. Përkufizojmë:

- S: të mbijetuarit e pritur në fund pjesëtuar me popullsinë potenciale, në `[0,1]`.
- R: `1-konsumiIPaplotësuar/kërkesaTotale`, në `[0,1]`.
- E: `0.5+0.5*g/(1+B+abs(g))`, ku B është prodhimi fillestar herë horizontin dhe `g=max(0,prodhimiTotal-mbetjet)-B`.
- C: rritja pozitive e teknologjisë pjesëtuar me një plus atë rritje.
- X: lokacionet e reja pjesëtuar me `max(1, numri fillestar i lokacioneve)`, në `[0,1]`.
- J: dobia e misioneve të përfunduara pjesëtuar me dobinë totale, ku dobia është `(1+prioriteti)*(1+rëndësia)`.

```text
Q = 30*S + 25*R + 10*E + 10*C + 10*X + 15*J
    - 2*b(kostoTransporti,D) - 2*b(karburant,D) - 2*b(energji,D)
    - 5*b(mbetje,D) - 2*b(rrezikAditiv,1) - 5*pjesaEMisioneveTëDështuara
CivilizationScore = Q - b(milisekondaLlogaritje,1000) - b(memorieMaksimale,256 MiB)
```

**Arsyetimi i peshave.** Specifikimi kërkon që peshat të përcaktohen dhe të arsyetohen; ato janë zgjedhje e projektit, jo koeficientë zyrtarë.

| Komponenti | Pesha | Arsyeja |
|---|---:|---|
| S: mbijetesa e popullsisë | 30 | Humbja e jetës nuk kthehet; është qëllimi parësor i qytetërimit |
| R: siguria e resurseve | 25 | Mungesat e ushqimit, ujit dhe ilaçeve shkaktojnë humbjen e popullsisë; parandalimi i tyre është shkaku, mbijetesa pasoja |
| J: suksesi i misioneve | 15 | Mat drejtpërdrejt punën e planifikuesit (prioritet × rëndësi), por është mjet për S dhe R, jo qëllim në vetvete |
| E: rritja ekonomike | 10 | Përfitim afatgjatë nga ndërtimet; dytësor ndaj mbijetesës |
| C: progresi shkencor | 10 | Si më sipër |
| X: zgjerimi territorial | 10 | Si më sipër |

Shuma e peshave pozitive është 100, kështu që Q lexohet si përqindje. Penalitetet (transporti, karburanti, energjia, mbetjet, rreziku, dështimet) janë të kufizuara me `b(x,a)=x/(a+x)` dhe së bashku heqin të shumtën 18 pikë: kostot ndikojnë në zgjedhje, por nuk mund ta bëjnë më të mirë një plan që lë njerëz pa furnizim.

**Analiza e ndjeshmërisë.** Për të treguar që përfundimet nuk varen nga këta numra të saktë, `tools/Run-AlgorithmComparison.py --only weights` i prodhon planet një herë me peshat parazgjedhur: greedy, hill climbing, kalitja dhe GA, me 40 vlerësime, K=4 anije kandidate dhe 3 farë, në Small dhe Medium, me përmbajtje bazë dhe të plotë. Pastaj i rivlerëson me 14 grupe peshash: parazgjedhja, secila peshë ×0.5 dhe ×1.5 (peshat pozitive rishkallëzohen në shumën 100) dhe peshat e barabarta (16.7 secila). Për çdo grup krahasohet renditja e metodave me renditjen parazgjedhur me korrelacionin e Kendall (1 = e njëjta renditje).

| Rezultati (56 kombinime: 14 grupe peshash × 4 datasete) | Vlera |
|---|---:|
| Renditja e metodave e pandryshuar (Kendall = 1) | **54 / 56** |
| Metoda më e mirë e pandryshuar | **54 / 56** |
| Greedy mbetet i fundit (kërkimi gjithmonë ndihmon) | **56 / 56** |
| Kendall më i ulët | 0.67 (vetëm J ×0.5 në Small dhe Small-full) |

I vetmi ndryshim ndodh kur pesha e misioneve përgjysmohet: në Small hill climbing dhe kalitja ndërrojnë vendet, me një diferencë 0.005–0.007 pikë Q, brenda zhurmës së farave. Pra përfundimet e krahasimeve në këtë raport (kërkimi mbi greedy dhe renditja e metodave) nuk varen nga zgjedhja e saktë e peshave. Kufizimi: planet prodhohen me peshat parazgjedhur dhe vetëm rivlerësohen. Një optimizues që e njeh peshën e re mund të zgjedhë plane të tjera, por kjo do të ndryshonte vetëm planet, jo modelin e vlerësimit. Të dhënat janë te [weight-sensitivity.csv](docs/experiments/weight-sensitivity.csv) dhe [weight-components.csv](docs/experiments/weight-components.csv). Për ushqim/ujë të paplotësuar u me konsum ditor c>0, popullsia bëhet `P*exp(-0.02*u/c)`: model sintetik mbijetese, jo biologji.

**Pikëzimi i garës.** Specifikimi jep modelin `Score = αQ - βT - γM - δR`. Programi e llogarit drejtpërdrejt me `--score-weights α,β,γ,δ`:

```text
Score = α*Q - β*T - γ*M - δ*R
T = koha totale e ekzekutimit në sekonda (ngarkim + planifikim + simulim)
M = memoria maksimale rezidente në MiB
R = 100 * (b(kostoTransporti,D) + b(karburant,D) + b(rrezikAditiv,1)) / 3   ∈ [0,100]
```

Q dhe R janë në të njëjtën shkallë 0–100, kështu që koeficientët zyrtarë mund të futen pa ndryshuar kodin. Pa opsionin, peshat janë `(1,0,0,0)` dhe `Score = Q`. Raporti shton kolonat `competition_score`, `score_alpha`, `score_beta`, `score_gamma`, `score_delta` dhe `operational_cost_index`, dhe CLI shtyp zbërthimin, p.sh. `Competition score: 72.04 = 1*Q(74.33) - 0.5*T(0.04 s) - 0.01*M(4.85 MiB) - 0.2*R(11.11)`. Një pikë më e lartë është më e mirë. Meqë T dhe M hyjnë në pikë, përshpejtimet e përshkruara te [shkallëzimi](#shkallëzimi-i-pipeline-it-parazgjedhur) rrisin drejtpërdrejt pikën e garës.

**Si krahasohet.** Të gjitha ekipet ekzekutohen në të njëjtën galaktikë, me të njëjtin buxhet dhe me të njëjtat koeficientë. Për secilin ekip llogariten katër numra dhe pastaj një pikë e vetme:

1. **Q** (0–100): sa mirë u kujdes plani për qytetërimin. Më i madh = më mirë.
2. **T**: sa sekonda zgjati ekzekutimi. Më i vogël = më mirë.
3. **M**: sa MiB memorie u përdorën. Më i vogël = më mirë.
4. **R** (0–100): sa kushtuan transporti, karburanti dhe rreziku. Më i vogël = më mirë.
5. `Score = α*Q - β*T - γ*M - δR`: Q shton pikë, kurse T, M dhe R heqin pikë. Ekipi me Score më të madh renditet më lart.

Koeficientët vendosin sa peshon secili. Me `α=1, β=0.5, γ=0.01, δ=0.1` (vlera ilustruese, jo zyrtare), një sekondë kushton 0.5 pikë, 100 MiB kushtojnë 1 pikë, dhe 10 njësi të R kushtojnë 1 pikë. `tools/Score-Table.py` e nxjerr tabelën për çdo dataset dhe planifikues, kështu që dy versione ose dy metoda mund të krahasohen me të njëjtat pesha:

```text
python tools/Score-Table.py --weights 1,0.5,0.01,0.1 --planners greedy,auto work/datasets/Small work/datasets/Medium work/datasets/Large
```

| Dataseti | Planifikuesi | Q | T (s) | M (MiB) | R | Score |
|---|---|---:|---:|---:|---:|---:|
| Small | greedy | 61.71 | 0.01 | 5.1 | 56.53 | 56.00 |
| Small | auto | 63.14 | 0.04 | 5.4 | 54.50 | **57.62** |
| Medium | greedy | 61.67 | 2.83 | 9.2 | 54.54 | 54.71 |
| Medium | auto | 65.41 | 0.57 | 9.9 | 59.87 | **59.04** |
| Large | greedy | 54.23 | 6.12 | 41.5 | 21.42 | 48.61 |
| Large | auto | 65.67 | 0.80 | 47.3 | 59.18 | **58.88** |

Shembull për Medium/auto: `1*65.41 - 0.5*0.57 - 0.01*9.9 - 0.1*59.87 = 65.41 - 0.29 - 0.10 - 5.99 = 59.04`. `auto` fiton në të tria madhësitë. Në Medium dhe Large, `auto` ka R më të lartë, sepse kryen më shumë misione dhe udhëton më shumë, por Q shumë më i lartë dhe koha më e shkurtër e kompensojnë. Kjo tregon pse pika e garës duhet parë e plotë dhe jo vetëm një nga termat. `greedy` këtu kontrollon të gjitha anijet për çdo mision (pa kufirin K të anijeve kandidate që vendos `auto` mbi 200 misione), prandaj është më i ngadaltë se `auto` në Medium dhe Large.

Hibridi optimizon Q pa zhurmën e kohës së makinës. Pikëzimi përfundimtar penalizon koston e llogaritjes, prandaj një ekzekutim më i shpejtë merr `civilization_score` pak më të lartë me të njëjtat rezultate. `planning_score` historik nuk duhet përzier numerikisht me pikëzimin e plotë.

## Pasiguria

**Në planifikim.** Çdo rrugë mund të ketë një interval kohe (`route-uncertainty.csv`: rruga zgjat ndërmjet `travel_hours*(1-max_early_fraction)` dhe `travel_hours*(1+max_delay_fraction)`, ku `travel_hours` është koha e pritur). Shembulli i specifikimit "pritet 10 h, e mundshme 8–15 h, dështim 4%" shkruhet `max_delay_fraction=0.5`, `max_early_fraction=0.2`, `reliability=0.96`. Datasetet me përmbajtje të plotë i japin çdo rruge një interval vonese (më të madh për vrimat e krimbit) dhe një interval mbërritjeje të hershme `min(0.3, 0.4*vonesa)`. Planet mbajnë vonesën shtesë më të keqe `delayHours` të rrugëve të tyre. Kontrollet e afatit përdorin mbërritjen robuste `nisja + (orë + lambda*delayHours)/shpejtësia`, me `--robustness lambda` në [0,1] (parazgjedhje 1, rasti më i keq i çdo rruge). Besueshmëria hyn në koston e rrugës, pragun e misionit dhe kërkimin Pareto.

**Pas planifikimit.** Skenarët me farë mostrojnë në mënyrë të pavarur disponueshmërinë e rrugëve/anijeve nga besueshmëritë e hyrjes dhe shumëzuesit e kohës së rrugëve uniformisht në `[1-e, 1+f]`, ku e është intervali i hershëm i rrugës dhe f intervali i vonesës (ose `--max-delay-fraction`). Pra një rrugë mund të dalë edhe më e shpejtë se plani, jo vetëm më e ngadaltë. Caktimet fillestare mbeten fikse; mbërritjet e vonuara dështojnë afatet origjinale. Mesatarja, rezultati më i keq dhe devijimi standard përshkruajnë shpërndarje të supozuara, jo besueshmëri të kalibruar.

```powershell
./build/chronos_nexus.exe --dataset ./datasets/kaggle-openflights --until-hours 240 --planner hybrid --search-evaluations 12 --uncertainty-samples 100 --max-delay-fraction 0.3 --seed 42 --uncertainty-report ./work/stress.csv --summary
```

## Analiza e kompleksitetit

Le të jenë V/E/M/S/F lokacionet/brinjët/misionet/anijet/objektet, B buxheti i plotë i kufizuar, K kufiri i anijeve të afërta, H vlerësimet hibride, A augmentimet e rrjedhës, L elementet e rrugëve të ruajtura, N ngjarjet dhe `R<=7V` stoqet. Shënojmë `Dg=(V+E)log(V+E)`. J është numri i udhëtimeve të ekzekutuara dhe G madhësia e popullatës gjenetike. Kufijtë supozojnë kërkim hash me kohë konstante të pritur (vetëm jashtë cikleve të brendshme të kërkimit, të cilat përdorin vargje).

| Komponenti | Rasti më i mirë ose shkurtorja | Koha në rastin më të keq | Hapësira shtesë |
|---|---|---|---|
| BFS/DFS | Vetëm komponenti i arritshëm | `O(V+E)` | `O(V)` |
| Dijkstra | Burimi = destinacioni `O(1)` | `O(Dg)` përfshirë elementet e dyfishta në heap | `O(V+E)`; nisja e një kërkimi të ri `O(1)` me vula gjenerate |
| A* me pika referimi | `h` ekzakt në shteg: vendosen vetëm kulmet e shtegut | `O(Dg)` si Dijkstra; tabelat `O(16*Dg)` një herë për vektor peshash | `O(16V)` tabela |
| Kërkimi Pareto me kufizime | Optimumi skalar i realizueshëm: një Dijkstra | `O(cap*(V+E)*log(cap*E))` plus dy Dijkstra të kundërta | `O(cap*V)` etiketa |
| Shtylla Kruskal | Galaktikë bosh: konstante | `O((V+E) log(V+E))` | `O(V+E)` |
| Insertion sort | Radhë e renditur `O(M)` | `O(M^2)` | `O(1)` |
| Merge sort | `O(M log M)` | `O(M log M)` | `O(M)` |
| Greedy me të gjitha anijet | Asnjë kandidat i realizueshëm | `O(Dg+M log M+M*S*Dg)` | `O(V+E+M+S*V+L)` |
| Greedy i peshuar i afërt (parazgjedhje) | Pa rrugë të ngarkuar: një kërkim, pa punë anijesh | `O(M log M + M*(Dg + K*(P+Lq)))`; krasitja dhe pjesët e drejta zakonisht e mbajnë çdo kërkim shumë nën `Dg` | Bazë plus `O(V+E+S)` indekse dhe `O(M)` regjistër |
| Furnizimi me rrjedhë | Pa mungesa: vetëm skanimi i parashikimit | `O(Z*Dg + A*(D+Z)*16Z)` | `O(D+Z+16Z)` |
| Reagimi ndaj resurseve | Pa mungesë/anije të lirë: dalje e hershme | `O(Dg+V*(S*Dg+L)+M log M)` konservativisht | Pamje dhe angazhime plus shtigje |
| DP ekzakte e objekteve | Buxhet i dobishëm zero `O(F)` | `O(F*(B+1))` | `O(B)` numra dhe `O(F*(B+1))` bite |
| Përafrimi i objekteve | Pa kandidatë me pagesë: filtrim linear | `O(F log F)` | `O(F)` |
| Rrjedha me kosto minimale | Kërkesë zero `O(1)` pas ndërtimit | `O(A*V*E)` me SPFA | `O(V+E)` |
| Riparimi i k punëve | Asnjë punë e prekur | `O(V log V+E+M+L)` plus `O(k*S*Dg)` | Gjendje dhe shtigje të prekura |
| Hibridi / kalitja e simuluar | Një vlerësim bazë | H vlerësime planifikimi+ekzekutimi | Bazë plus `O(H*M)` renditje të ruajtura |
| Algoritmi gjenetik (steady-state) | Një mision: një vlerësim | H vlerësime; turniri `O(1)`, kryqëzimi OX dhe mutacioni `O(M)` për fëmijë, pra `O(H*(S+M))` | Popullata `O(G*M)`, `G=clamp(H/4,4,16)` |
| Tabelat e kostove të brinjëve | Pesha e përdorur më pak se 8 herë: pa tabelë | Ndërtimi `O(E)` për vektor peshash (maksimum 8); rifreskimi pas ndryshimit të një rruge `O(1)` për tabelë | `O(8E)` |
| Regjistrimi inkremental i ngjarjeve | Ngjarje që s'prek asnjë punë: `O(log S)` | Për ngjarje: `O(a log a)` mbi `a` punët aktive të anijes/resursit të prekur, në vend të `O(J)` skanimit të të gjitha udhëtimeve | `O(J)` indekse anije→punë dhe resurs→punë |
| Branch and Bound ekzakt | Kufiri krasit te rrënja: një vlerësim | `O(M! * M * S)`, S kostoja e një dekodimi; dominimi e ul shumë në praktikë | `O(M)` thellësi plus gjendjet e para `O(nyje * M)` |
| Riplanifikimi pas një ngjarjeje rruge | Asnjë plan i prekur: `O(1)` pas indeksit | Inkrementale: `k` plane të prekura `O(k*S*Dg)`; e plotë: të gjitha planet në pritje `O(P*S*Dg)` | Planet e prekura |
| U skenarë pasigurie | Një kopje grafi për mostër | U herë kopje, ekzekutim dhe riparim | Një skenar plus `O(U)` mostra |

**Rasti mesatar, aty ku ka kuptim.** Për Dijkstra dhe A* në grafet rastësore gjeometrike/unazore të përdorura këtu, një pyetje pikë-më-pikë vendos një pjesë të grafit që eksperimenti i rrugëve e mat drejtpërdrejt: me pika referimi, A* vendos 52–64% të lokacioneve që vendos Dijkstra (pakësim 36–47%), me kosto identike. Për merge sort mesatarja është e barabartë me rastin më të keq, `Theta(M log M)`; insertion sort mesatarisht `Theta(M^2)` në renditje të rastësishme. DP e knapsack-ut është `Theta(F*B)` në çdo hyrje. Kërkimi i peshuar ndalon pas një pjese të drejtë të buxhetit, kështu që kostoja mesatare për mision kufizohet nga ajo pjesë dhe jo nga `Dg`. Nuk është dhënë shpërndarje e hyrjeve të fshehura, prandaj kufij universalë të rastit mesatar për planifikuesin ose SPFA nuk do të ishin të justifikuar. Kohët empirike nuk provojnë kufij asimptotikë.

## Teknikat e reduktimit dhe buxhetet

Implementimi përdor cache rrugësh sipas shpejtësisë, refuzim fizik/aftësish para kërkimit, kërkim të peshuar të anijeve të afërta me krasitje sipas afatit, regjistër konservativ stoku, buxhete me ndarje të drejtë (edhe për kërkimin Pareto), eliminim të renditjeve të përsëritura, evolucion lazy të stokut, riparim të pjesshëm dhe DP/përafrim adaptiv.

`--max-search-nodes` kufizon saktësisht nxjerrjet nga radha (përfshirë elementet e vjetruara); `--max-candidates` kufizon kontrollet e anijeve. `--planner-ms` kontrollon kohën në kufijtë e kandidatëve dhe çdo 256 nxjerrje; `--search-ms` ndërmjet vlerësimeve; `--memory-mb` kontrollon memorien maksimale në mënyrë kooperative. Caktimet e përfunduara mbijetojnë ndërprerjen.

Për kufizim të gjithë procesit në Windows, `Run-Budgeted.ps1` e nis aplikacionin të pezulluar, e cakton në një Job Object, pastaj e vazhdon. Kufijtë e memories së angazhuar mbulojnë pemën e proceseve; një monitor kohe e ndërpret punën kur mbaron koha. Polling-u është të shumtën çdo 10 ms plus vonesat e OS, jo garanci kohe reale.

```powershell
./tools/Run-Budgeted.ps1 -Executable ./build/chronos_nexus.exe -OutputDirectory ./work/budgeted -Milliseconds 5000 -MemoryMiB 512 -Compiler g++ -Arguments @('--dataset','./datasets/kaggle-openflights','--until-hours','240','--plan-output','./work/budgeted/plan','--summary')
```

Kontrolloni së pari `budget-status.json`. Suksesi përdor planin e procesit. Mbarimi i kohës, i memories ose dështimi përdorin një plan rezervë qartazi bosh (`simulation_completed=false`); kurrë nuk fabrikohet ekzekutim ose pikëzim. Kodet: 0 përfundoi, 124 kohë, 125 memorie, 126 dështim i procesit, 127 dështim i përgatitjes. Mekanizmi përshkruhet në [dokumentacionin e Microsoft për Job Objects](https://learn.microsoft.com/en-us/windows/win32/procthread/job-objects).

## Dalja dhe statistikat

`--plan-output DIR` shkruan misionet/rrugët/alokimet, stoqet/popullsinë/flotën përfundimtare, ndërtimet e zgjedhura, parashikimet, zëvendësimet, komponentët e pikëzimit dhe konvergjencën e hibridit (shih [skemën](docs/INPUT_FORMAT.md#output-files)). `--report FILE` jep një rresht të detajuar statistikash; `--summary` ul fjalëshmërinë.

Numëruesit dallojnë punën e planit fillestar, punën totale të hibridit dhe reagimet/riparimet e mëvonshme. `states_explored` numëron zgjerimet e grafit, përfshirë rivizitat, jo gjendje të plota të ndryshme të qytetërimit. `candidate_reduction_percent=100*max(0,1-kontrolletFituese/(misione*anije))` përfshin punën e anashkaluar nga mbarimi i buxhetit, jo vetëm filtrimin. Kolonat e reja: `route_search`, `robustness`, `pareto_searches`, `pareto_repairs`, `pareto_abandoned`, `forecast_allocation`, `forecast_requested`, `forecast_planned`, `forecast_weighted`, `worse_accepted`, `replan` (`incremental` ose `full`). Me `--planner exact`, `search_evaluations` është numri i renditjeve të plota të vlerësuara, `search_nodes` numri i prefikseve, dhe `search_time_limit=1` do të thotë që kërkimi u ndal para se ta provonte optimumin. Distanca/rreziku përfshijnë afrimet bosh; rreziku është ekspozim aditiv, jo probabilitet dështimi. Koha e llogaritjes nuk përfshin eksportin përfundimtar; memoria maksimale është working set në Windows ose RSS në Linux/macOS.

## Krahasimet e algoritmeve (versioni aktual)

Të gjitha matjet në këtë seksion u bënë më 5 dhjetor 2026 në një laptop i5-7200U me 4 bërthama, nën ngarkesë të zakonshme në sfond, me `python tools/Run-AlgorithmComparison.py` (datasete me farën 42, topologji unazë, cilësimet e lëshuesit: 16M nxjerrje, 800k kontrolle, kufi planifikimi 20 s, horizont 240 orë). Rreshtat e papërpunuar dhe skriptet janë në [docs/experiments](docs/experiments/README.md). Kohët janë treguese; rezultatet (misione, Q) janë deterministe.

### Kërkimi i rrugës

300 pyetje të rastësishme për çdo dataset me peshat standarde. A* me pika referimi u krahasua me Dijkstra (kosto e barabartë në çdo pyetje: `cost_mismatches = 0`). Pyetjet me kufizime kërkojnë që shtegu të plotësojë 80% të orëve robuste të shtegut më të lirë dhe një prag besueshmërie.

| Dataseti | Lokacione / rrugë | Lokacione të vendosura: Dijkstra → A* | Pakësimi | ms për pyetje: Dijkstra / A* | Tabelat (ms, një herë) | Pyetje me kufizime: skalar / Pareto | Pareto të cunguar |
|---|---:|---:|---:|---:|---:|---:|---:|
| Small-full | 100 / 500 | 49.4 → 25.9 | 47.5% | 0.009 / 0.008 | 0.6 | 296 / 300 | 0 |
| Medium-full | 1,000 / 10,000 | 482 → 283 | 41.4% | 0.141 / 0.112 | 9.4 | 295 / 300 | 0 |
| Large-full | 10,000 / 100,000 | 4,915 → 3,125 | 36.4% | 2.96 / 2.77 | 207 | 66 / 292 | 44 |
| Large (basic) | 10,000 / 100,000 | 4,915 → 3,126 | 36.4% | 2.88 / 2.49 | 147 | 113 / 283 | 0 |

![Kërkimi i rrugës: lokacione, kohë dhe pyetje me kufizime](docs/experiments/route-search.svg)

Pas grafit me vargje të dendura, A* është më i shpejtë edhe në kohë, jo vetëm në lokacione. Më parë kufiri me 16 lexime të shpërndara në memorie e bënte A* më të ngadaltë se Dijkstra pavarësisht se vendoste më pak lokacione (Large-full: Dijkstra 5.3 ms, A* 6.3 ms). Kërkimi Pareto gjen shteg të realizueshëm aty ku shtegu skalar më i lirë dështon: në Large-full në 226 nga 300 pyetje. Në 44 pyetje u arrit kufiri i etiketave, prandaj për to optimaliteti nuk garantohet (raportohet `truncated`).

### Furnizimi i parashikuar: rrjedha me kosto minimale kundër greedy

Përmbajtje e plotë, parashikim 5-ditor, reagim ndaj ngjarjeve dhe buxhet ndërtimi 2,000.

| Madhësia | Njësi që mungojnë | Të planifikuara: greedy → rrjedhë | Misione të gjeneruara | Të përfunduara | Konsum i paplotësuar | Q: greedy → rrjedhë |
|---|---:|---:|---:|---:|---:|---:|
| Small | 10,359 | 8,878 (86%) → 10,359 (100%) | 43 → 63 | 45 → 51 | 51,144 → 51,089 | 65.17 → 64.43 |
| Medium | 81,751 | 69,519 (85%) → 81,751 (100%) | 370 → 528 | 645 → 746 | 337,276 → 330,667 | 68.33 → **68.79** |
| Large | 913,155 | 6,902 (0.8%) → 146,975 (16%) | 45 → 861 | 4,303 → 4,788 | 4,017,017 → 3,942,323 | 59.56 → 59.54 |

![Mungesa e parashikuar e mbuluar](docs/experiments/forecast-allocation.svg)

Rrjedha e mbulon plotësisht mungesën e parashikuar në Small dhe Medium dhe 21 herë më shumë në Large, ku rregulli greedy me një dhurues për mungesë ngec shpejt. Konsumi i paplotësuar bie dhe misionet e përfunduara rriten në çdo madhësi. Q (që varet edhe nga mbijetesa, kostot dhe misionet e dështuara) rritet në Medium (+0.46), është praktikisht i barabartë në Large (−0.02) dhe **bie në Small** (65.17 → 64.43): misionet shtesë kanë kosto transporti dhe rreziku, dhe disa dështojnë për shkak të ngjarjeve. Pra rrjedha është më e mirë për qëllimin e saj (mbulimin e mungesave), jo gjithmonë për Q.

### Afatet robuste nën pasiguri

Çdo plan u testua në 20 skenarë ku çdo rrugë zgjat nga koha e saj më e shkurtër deri te më e gjata (mbërritje të hershme dhe vonesa, farë 7). Robustness 0 përdor kohët e pritura; robustness 1 rastin më të keq të çdo rruge.

| Madhësia | Caktime: 0 → 1 | Q i planit: 0 → 1 | Q mesatar në skenarë: 0 → 1 | Q më i keq: 0 → 1 | Devijimi standard: 0 → 1 |
|---|---:|---:|---:|---:|---:|
| Small | 50 → 50 | 64.34 → 64.55 | 62.57 → 62.98 | 61.23 → 61.61 | 0.63 → 0.64 |
| Medium | 768 → 755 | 68.69 → 68.39 | 60.97 → 62.49 | 59.73 → 61.51 | 0.59 → 0.52 |
| Large | 4,955 → 4,836 | 60.05 → 59.54 | 54.19 → 54.78 | 53.79 → 54.57 | 0.23 → 0.14 |

![Q nën pasiguri](docs/experiments/robustness.svg)

Planifikimi robust pranon pak më pak caktime (Large: 119 më pak) dhe për këtë arsye ka Q pak më të ulët në Medium e Large kur gjithçka shkon sipas pritjes. Nën pasiguri, mesatarja dhe rasti më i keq përmirësohen në çdo madhësi (Medium: +1.52 mesatarisht, +1.78 në rastin më të keq), dhe devijimi bie në Medium e Large. Ky është shkëmbimi klasik ndërmjet optimizmit dhe robustësisë.

### Kalitja e simuluar, hill climbing dhe algoritmi gjenetik

`--metaheuristic genetic` përdor një **algoritëm gjenetik** (GA) në të njëjtën hapësirë dhe me të njëjtin buxhet vlerësimesh si dy metodat e tjera:

```text
popullata = [renditja sipas afatit (greedy), renditja sipas prioritetit,
             kopje të greedy me disa shkëmbime të rastit]          // P = vlerësime/4, në [4,16]
përsërit derisa të mbarojë buxheti:
    A, B = dy turne binare (më i miri nga dy anëtarë të rastit)
    fëmija = OX(A, B)          // një pjesë e A mban pozicionet, pjesa tjetër ndjek renditjen e B
    me probabilitet 0.5: shkëmbe ose zhvendos një mision
    nëse fëmija nuk është parë: dekodo (greedy) + ekzekuto + vlerëso
    nëse fëmija > më i dobëti i popullatës: zëvendëso më të dobëtin    // elitizëm
```

Kryqëzimi OX jep gjithmonë një permutacion të vlefshëm. Popullata nis nga greedy, sepse renditjet krejt të rastit dekodohen në plane shumë të dobëta. Inkumbenti nuk zbret kurrë nën greedy (e njëjta garanci si te kalitja). Kompleksiteti është `O(vlerësime * S)`, si te metodat e tjera, plus `O(P * M)` memorie për popullatën.

Planifikuesi hibrid në katër datasete Small, 5 farë, 40 dhe 150 vlerësime. Vlerat janë fitimi mesatar i Q mbi planin greedy (min–max në kllapa).

| Dataseti | Q greedy | 40 vlerësime: HC | 40: SA | 40: GA | 150 vlerësime: HC | 150: SA | 150: GA |
|---|---:|---:|---:|---:|---:|---:|---:|
| Small (basic) | 61.71 | +1.46 (1.19–1.64) | +1.43 (1.31–1.58) | **+1.52** (1.08–1.92) | +1.91 (1.68–2.14) | +1.97 (1.69–2.23) | **+2.09** (1.77–2.42) |
| Small-full | 57.70 | +1.18 (0.92–1.36) | +1.10 (0.89–1.44) | **+1.23** (0.49–1.65) | +1.58 (1.39–1.70) | **+1.82** (1.66–1.94) | +1.73 (1.49–1.87) |
| Small-full, graf rastësor | 57.57 | **+0.48** (0.42–0.51) | **+0.48** (0.36–0.54) | +0.38 (0.13–0.51) | **+0.90** (0.52–1.12) | +0.75 (0.48–1.09) | +0.69 (0.28–0.93) |
| Small-full, graf me qendra | 61.15 | **+0.13** (0.03–0.24) | **+0.13** (0.05–0.25) | +0.10 (0.00–0.26) | +0.31 (0.16–0.61) | +0.20 (0.16–0.37) | **+0.44** (0.12–0.55) |

![Fitimi i Q nga metaheuristikat](docs/experiments/metaheuristic.svg)

Rezultati është i përzier dhe e raportojmë ashtu siç është. **GA ka mesataren më të mirë në 4 nga 8 kombinimet** (Small me 40 dhe 150 vlerësime, Small-full me 40, grafi me qendra me 150), por ka edhe shpërndarjen më të madhe mes farave dhe humbet në grafin rastësor. Prandaj `auto` nuk e zgjedh vetë: GA mbetet opsion i matur, jo parazgjedhje. Të tri metodat e përmirësojnë greedy-n në çdo farë (inkumbenti nuk zbret kurrë). Me 40 vlerësime janë praktikisht të barabarta. Me 150 vlerësime kalitja fiton në dy datasetet unazë (+0.24 në Small-full) dhe humbet në grafet rastësor dhe me qendra, ku kërkimi duket më i kufizuar nga struktura e grafit sesa nga optimumet lokale. Kalitja pranon 9–61 renditje më të këqija për ekzekutim; me më shumë vlerësime dhe temperatura të akorduara për çdo topologji rezultati mund të ndryshojë.

### Hibridi kundër greedy: cilësia, koha, memoria, konvergjenca dhe gjendjet

Specifikimi kërkon që hibridi të krahasohet me greedy në pesë masa. Eksperimenti (`--only hybrid`) i mat të pesta në Small, Medium dhe Large (basic): 40 vlerësime, 3 farë, pa ndalim nga koha (`--search-ms 600000`), me `--candidate-ships 4` mbi 200 misione si te `auto`. Vlerat janë mesatare mbi farat; "gjendje" janë nyjet e kërkimit të rrugëve (`states_explored`).

| Madhësia | Metoda | Q mesatar | Fitimi mbi greedy | Q më i mirë | Të kryera | Koha e planifikimit (s) | Memoria maksimale (MiB) | Vlerësime | Gjendje të eksploruara |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Small (50 misione) | Greedy | 61.71 | — | 61.71 | 37 | 0.004 | 5.0 | 1 | 0.01 M |
| | Hill climbing | 63.09 | +1.38 | 63.24 | 36 | 0.12 | 5.2 | 40 | 0.43 M |
| | Kalitja | 63.13 | +1.42 | 63.17 | 36 | 0.15 | 5.3 | 40 | 0.43 M |
| | GA | **63.16** | **+1.45** | **63.45** | 38 | 0.14 | 5.3 | 40 | 0.51 M |
| Medium (500) | Greedy | 65.33 | — | 65.33 | 459 | 0.04 | 9.2 | 1 | 0.08 M |
| | Hill climbing | **65.53** | **+0.20** | **65.63** | 466 | 2.01 | 10.0 | 40 | 3.17 M |
| | Kalitja | 65.52 | +0.19 | 65.57 | 463 | 1.95 | 10.0 | 40 | 3.18 M |
| | GA | 65.49 | +0.16 | 65.56 | 462 | 1.80 | 10.4 | 40 | 3.17 M |
| Large (5,000) | Greedy | 65.67 | — | 65.67 | 4,569 | 0.72 | 47.2 | 1 | 0.83 M |
| | Hill climbing | **65.71** | **+0.04** | **65.73** | 4,577 | 25.5 | 52.3 | 40 | 33.1 M |
| | Kalitja | 65.68 | +0.01 | 65.69 | 4,573 | 24.6 | 52.2 | 40 | 33.1 M |
| | GA | 65.68 | +0.01 | 65.70 | 4,570 | 24.7 | 56.1 | 40 | 33.0 M |

![Konvergjenca e hibridit](docs/experiments/hybrid-convergence.svg)

**Konvergjenca** (figura, farë 1): sa vlerësime duhen për 90% të fitimit përfundimtar. Small: GA 14, kalitja 26, hill climbing 37. Medium: kalitja 19, GA 23, hill climbing 32. Large: kalitja 10, hill climbing 35; GA nuk e kaloi greedy-n me farën 1. Hill climbing konvergjon gjithmonë më ngadalë, sepse pranon vetëm përmirësime dhe ngec më gjatë në pllaja.

**Çka tregon.**

1. **Cilësia.** Hibridi nuk është kurrë më i keq se greedy dhe fiton qartë në instanca të vogla (+2.3% në Small). Fitimi bie me madhësinë: 40 renditje janë një mostër shumë e vogël nga `M!` renditjet e 5,000 misioneve.
2. **Koha.** Çdo vlerësim është një planifikim plus një ekzekutim i plotë, kështu që koha rritet afërsisht `H` herë. Large merr 25 s në vend të 0.7 s.
3. **Memoria.** Shtesa është vetëm 4–19%: renditjet e ruajtura dhe, te GA, popullata (`O(G*M)`), që e bën GA-në më të rëndën.
4. **Gjendjet.** Rriten afërsisht 40 herë, një dekodim për vlerësim, në përputhje me `O(H*S)` në tabelën e kompleksitetit.

Kjo e arsyeton rregullin e `auto`: hibridi zgjidhet vetëm kur buxheti kohor e lejon (deri në 2,000 misione); në Large dhe Extreme mbetet greedy, sepse +0.04 Q nuk ia vlen 35 herë më shumë kohë.

### Ekzakt kundër heuristikave: Branch and Bound

`tools/exact_benchmark.cpp` merr nën-instanca të Small: n misione të rastësishme (n = 4–10) dhe 2 anije të rastësishme (pak anije, që misionet të konkurrojnë), 5 farë për çdo n. Për çdo instancë krahason greedy-n, hill climbing, kalitjen e simuluar dhe algoritmin gjenetik (60 vlerësime secila) me optimumin e provuar të B&B, dhe deri në n=8 e verifikon B&B me enumerimin e plotë të `n!` renditjeve. Vlerat janë mesatare; "humbja" është Q i optimumit minus Q i metodës, në kllapa sa herë metoda e gjeti optimumin.

| n | Humbja e greedy | Humbja e hill climbing | Humbja e kalitjes | Humbja e GA | B&B: koha (renditje të vlerësuara) | Enumerimi i plotë: koha (renditje) |
|---:|---:|---:|---:|---:|---:|---:|
| 4 | 9.93 | 0.00 (5/5) | 0.00 (5/5) | 0.00 (5/5) | 6 ms (7) | 6 ms (24) |
| 5 | 13.78 | 0.00 (5/5) | 0.00 (5/5) | 0.00 (5/5) | 14 ms (12) | 27 ms (120) |
| 6 | 13.33 | 0.17 (4/5) | 0.07 (4/5) | 0.00 (5/5) | 44 ms (27) | 186 ms (720) |
| 7 | 20.95 | 0.00 (5/5) | 0.02 (4/5) | 1.10 (3/5) | 208 ms (95) | 1,579 ms (5,040) |
| 8 | 11.19 | 0.00 (5/5) | 0.09 (4/5) | 0.02 (4/5) | 356 ms (95) | 12,068 ms (40,320) |
| 9 | 7.90 | 0.00 (5/5) | 0.00 (5/5) | 0.01 (4/5) | 1,255 ms (179) | — |
| 10 | 23.84 | 2.89 (3/5) | 2.59 (3/5) | 4.60 (3/5) | 2,808 ms (207) | — |

![Largësia nga optimumi](docs/experiments/exact-gap.svg)

![Branch and Bound kundër enumerimit të plotë](docs/experiments/exact-search.svg)

- **Korrektësia:** në të 25 instancat me n ≤ 8, B&B dha të njëjtin optimum si enumerimi i plotë (mjeti ndalon me gabim nëse jo).
- **Efikasiteti:** dominimi i gjendjeve dhe kufiri e ulin numrin e renditjeve të plota nga `n!` në dhjetëra ose qindra: në n=8, 95 në vend të 40,320, dhe B&B është 34 herë më i shpejtë. Rritja mbetet eksponenciale (n=10 merr 2.8 s), prandaj B&B përdoret vetëm për instanca të vogla.
- **Heuristikat:** greedy humb mesatarisht 8–24 pikë Q, ndërsa kërkimi lokal me 60 vlerësime e gjen optimumin në 32 nga 35 instanca me hill climbing, 30 nga 35 me kalitje dhe 29 nga 35 me algoritmin gjenetik. Humbja e tyre rritet në n=10 (2.6–4.6 pikë), sepse hapësira 10! = 3.6 milionë është shumë më e madhe se 60 vlerësime. Kjo justifikon zgjedhjen e `auto`: B&B për instancat shumë të vogla, kërkim lokal për ato të mesme.
- **Kufizimi:** optimumi është mbi renditjet që dekodon planifikuesi greedy, jo mbi të gjitha planet e mundshme (p.sh. një mision mund të marrë anije tjetër nga ajo që zgjedh dekoderi). Është krahasim i drejtë sepse heuristikat kërkojnë në të njëjtën hapësirë.

### Riplanifikimi inkremental kundër rillogaritjes së plotë

Datasetet me përmbajtje të plotë (ngjarje rrugësh, anijesh dhe resursesh) me `--replan incremental` (parazgjedhje) dhe `--replan full`, mediana e 3 ekzekutimeve (Large full: 1 ekzekutim, zgjat më shumë se gjysmë minute).

| Dataseti | Mënyra | Plane të anuluara | Caktime të riplanifikuara | Koha e riparimit | Nyje kërkimi | Të përfunduara / të dështuara | Q | Koha totale |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Small-full | inkrementale | 0 | 4 | 0.4 ms | 750 | **51** / 6 | **64.43** | 0.09 s |
| Small-full | e plotë | 15 | 17 | 1.7 ms | 3,329 | 50 / 8 | 64.23 | 0.10 s |
| Medium-full | inkrementale | 17 | 10 | 94 ms | 77,189 | **746** / 22 | **68.79** | 2.2 s |
| Medium-full | e plotë | 2,747 | 2,720 | 493 ms | 862,309 | 724 / 44 | 68.43 | 2.4 s |
| Large-full | inkrementale | 77 | 107 | 4.1 s | 2.3M | **4,788** / 132 | **59.54** | 7.8 s |
| Large-full | e plotë | 75,552 | 75,509 | 30.8 s | 30.3M | 4,700 / 221 | 59.40 | 34.7 s |

![Riplanifikimi inkremental kundër të plotit](docs/experiments/replanning.svg)

Riparimi inkremental anulon 160–980 herë më pak plane dhe është 4–7.5 herë më i shpejtë në riparim (Large: 4.1 s kundër 30.8 s, koha totale 7.8 s kundër 34.7 s). Megjithatë cilësia nuk bie, madje është pak më e mirë: rillogaritja e plotë fillon nga gjendja aktuale dhe ndërton sërish me greedy edhe planet që ishin të mira, kështu që ndryshon pa nevojë caktime të realizueshme dhe humbet disa misione. Kjo e konfirmon zgjedhjen e dizajnit: vetëm vendimet e prekura rillogariten, të tjerat ruhen.

### Rastet më të këqija dhe rastet e vështira

Large (përmbajtje bazë, 10,000 lokacione, 100,000 rrugë, 5,000 misione), mediana e 3 ekzekutimeve. Afatet e të gjitha misioneve shkurtohen derisa shumica bëhen të parealizueshme, dhe në rastin e fundit rrjeti ndahet në dy gjysma pa asnjë rrugë mes tyre.

| Rasti | Të caktuara / të paplanifikuara | Kandidatë anije | Nyje kërkimi | Kërkime Pareto (të ndërprera) | Koha e planifikimit | Q | Ndalimi |
|---|---:|---:|---:|---:|---:|---:|---|
| afati x1.0 (normal) | 4,569 / 431 | 14,752 | 0.83M | 2 (0) | 0.93 s | 65.67 | i plotë |
| afati x0.5 | 3,733 / 1,267 | 9,410 | 0.96M | 40 (0) | 1.04 s | 63.42 | i plotë |
| afati x0.25 | 2,212 / 2,788 | 4,195 | 4.1M | 446 (341) | 2.24 s | 59.31 | i plotë |
| afati x0.1 | 782 / 4,218 | 1,118 | 7.2M | 2,079 (1,982) | 3.70 s | 55.58 | buxheti i nyjeve |
| rrjet i ndarë | 4,488 / 512 | 14,520 | 0.75M | 0 (0) | 0.68 s | 65.41 | i plotë |

![Rastet më të këqija](docs/experiments/worst-case.svg)

- **Afatet e ngushta janë rasti më i keq i planifikuesit.** Kur rruga më e lirë nuk e plotëson afatin robust, provohet kërkimi Pareto (dy Dijkstra të kundërta dhe etiketa për çdo nyje). Me afatet x0.1, 2,079 kërkime Pareto dhe 8.7 herë më shumë nyje se në rastin normal; kërkimi ndalon te buxheti i nyjeve (16M), kështu që koha mbetet e kufizuar (3.7 s) edhe në rastin më të keq. Nënbuxheti i Pareto-s i ndërpret 95% të këtyre kërkimeve para se ta harxhojnë gjithë buxhetin.
- **Kandidatët bien kur misionet janë të parealizueshme**, sepse kontrolli paraprak (karburanti, afati, besueshmëria) i refuzon anijet para kërkimit të afrimit.
- **Rrjeti i ndarë nuk është rast i shtrenjtë.** Misionet mes dy gjysmave nuk kanë shteg; Dijkstra e kundërt e shteron vetëm komponentin e vet dhe misioni refuzohet shpejt (0.68 s, më pak se rasti normal). Humbja e cilësisë vjen vetëm nga 81 misionet që bëhen të pamundura.

### Shkallëzimi i pipeline-it parazgjedhur

Cilësimet e lëshuesit, tri përsëritje (një për Extreme), mediana e kohës. Përmbajtja e plotë shton parashikimin, ngjarjet dhe ndërtimin.

| Përmbajtja | Madhësia | Anije | Ngjarje | Misione (gjithsej) | Të përfunduara / të dështuara / të paplanifikuara | Q | Sekonda | MiB maks. | Kërkimi | Ndalimi |
|---|---|---:|---:|---:|---:|---:|---:|---:|---|---|
| basic | Small | 10 | 0 | 50 | 37 / 0 / 13 | 63.14 | 0.05 | 5.5 | A* (ALT) | i plotë |
| basic | Medium | 100 | 0 | 500 | 462 / 0 / 38 | 65.41 | 0.57 | 12.1 | A* (ALT) | i plotë |
| basic | Large | 1,000 | 0 | 5,000 | 4,569 / 0 / 431 | 65.67 | 0.85 | 73.0 | A* (ALT) | i plotë |
| basic | **Extreme** | 20,000 | 0 | 100,000 | **96,151** / 0 / 3,849 | 67.37 | 12.6 | 882 | Dijkstra | i plotë |
| full | Small | 10 | 39 | 122 | 51 / 6 / 70 | 64.43 | 0.08 | 6.7 | A* (ALT) | i plotë |
| full | Medium | 100 | 58 | 1,040 | 746 / 22 / 282 | 68.79 | 1.51 | 20.6 | A* (ALT) | i plotë |
| full | Large | 1,000 | 579 | 5,981 | 4,788 / 132 / 1,122 | 59.54 | 6.02 | 134.7 | A* (ALT) | i plotë |
| full | **Extreme** | 20,000 | 580 | 101,374 | **95,071** / 66 / 6,257 | 62.19 | 25.7 | 1,578 | Dijkstra | i plotë |

![Shkallëzimi: misione, kohë dhe memorie](docs/experiments/scaling-current.svg)

Tri përsëritjet japin rezultate identike; ndryshon vetëm koha. Në të gjitha madhësitë planifikuesi përfundon brenda buxhetit (`i plotë`); misionet e paplanifikuara janë të parealizueshme me flotën e lirë dhe afatet, jo të ndërprera. Në Medium, meta-optimizimi tani zgjedh hibridin (një vlerësim kushton 64–150 ms, buxheti 5 s), prandaj Medium përfundon 3 (basic) dhe 14 (full) misione më shumë se me greedy, me më shumë kohë llogaritjeje (0.12 → 0.70 s, 0.41 → 1.84 s).

Para nënbuxhetit për kërkimin Pareto, Extreme ndalonte te buxheti i nyjeve me vetëm **70,324** (basic) dhe **70,197** (full) misione të përfunduara, sepse 15–16 kërkime Pareto (dy Dijkstra të kundërta mbi 100,000 lokacione secila) harxhonin rreth gjysmën e 16M nxjerrjeve pa riparuar asnjë mision. Me nënbuxhetin, kërkimet Pareto (29–31) ndalohen te pjesa e tyre dhe planifikimi i Extreme përfundon brenda kufirit 20 s: **96,151** (basic) dhe **95,071** (full) misione të përfunduara, me Q 67.37 dhe 62.19. Në një matje të mëparshme në të njëjtin laptop i njëjti kod ndalonte te kufiri 20 s me 90,739 dhe 85,367; afër kufirit kohor rezultati varet nga shpejtësia e makinës, prandaj kohët e Extreme ndryshojnë nga ekzekutimi në ekzekutim. Më parë, në Extreme full 47.1 s nga 72.6 shkonin në ekzekutim (riparimi pas ngjarjeve 14.7 s, reagimet ndaj resurseve 20.6 s) dhe planifikimi merrte 17–20 s. Optimizimet e 6 dhjetorit (tabela më poshtë) i ulën në **10–12 s** ekzekutim dhe **8.5 s** planifikim: Extreme full përfundon tani në 25.7 s në vend të 72.6 s, Extreme basic në 12.6 s në vend të 21.8 s, me të njëjtat misione dhe të njëjtin Q. Planifikimi i Extreme tani mbetet më shumë se 10 s nën kufirin 20 s, kështu që rezultati nuk varet më nga shpejtësia e makinës si më parë. Tabelat e kostove shtojnë rreth 12 MB për çdo vektor peshash (1.5 milionë rrugë), prandaj memoria maksimale e Extreme u rrit me 23–80 MiB.

### Të dhënat reale: Kaggle OpenFlights

Përveç galaktikave sintetike, programi testohet në rrjetin real të fluturimeve të botës, nga dy datasete OpenFlights në Kaggle (licenca ODbL):

1. [Flight Route Database](https://www.kaggle.com/datasets/open-flights/flight-route-database): 67,663 fluturime, pra kush fluturon ku dhe me cilën kompani.
2. [Airports, Train Stations, and Ferry Terminals](https://www.kaggle.com/datasets/open-flights/airports-train-stations-and-ferry-terminals): koordinatat e çdo aeroporti.

`tools/Import-KaggleRoutes.ps1 -AirportsCsv` i bashkon: çdo aeroport bëhet planet, çdo lidhje e drejtuar bëhet rrugë.

| Vlera | Prejardhja |
|---|---|
| Aeroportet, lidhjet, emrat, koordinatat (`location-details.csv`) | **E vëzhguar** |
| Distanca e rrugës | **E vëzhguar**: distanca e rrethit të madh (formula haversine) ndërmjet koordinatave reale, p.sh. Frankfurt–Paris 449 km |
| Kapaciteti i rrugës | **E vëzhguar**: 100 njësi për çdo kompani ajrore që fluturon atë lidhje |
| Koha, karburanti, rreziku, besueshmëria | **E derivuar nga distanca**: 0.5 h + km/800; km/100; fluturimet e gjata janë pak më të rrezikshme |
| Popullsia dhe konsumi i ushqimit | **E derivuar nga lidhshmëria**: aeroportet me më shumë lidhje shërbejnë qytete më të mëdha |
| Stoku fillestar, anijet, misionet, ndërprerjet | **Të simuluara**, deterministe: stok 2–8 ditë, mbyllje e 1% të aeroporteve më të ngarkuara nga ora 24 në 48 (mot i keq), rënie e prodhimit, anije të prishura |

Kështu algoritmet e rrugëve kanë kuptim të vërtetë: lidhja më e gjatë (16,082 km) kushton 36 herë më shumë karburant se Frankfurt–Paris, dhe Dijkstra/A* zgjedhin ndalesa reale. Rezultatet me cilësimet e lëshuesit (`./Run-Chronos.ps1 -Scenario Kaggle` / `KaggleFull`), 240 orë:

| Dataseti | Metoda | Q | Të kryera | Të dështuara | Pa caktim | Ngjarje | Plane të riparuara | Koha (s) | Memoria (MiB) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Kaggle (100 aeroporte, 3,940 rrugë) | Greedy | 62.66 | 209 | 32 | 50 | 368 | 2 | 0.04 | 8.4 |
| | Auto (hibrid, 12 vlerësime) | **62.84** | **214** | 32 | 45 | 368 | 3 | 0.26 | 8.9 |
| KaggleFull (3,330 aeroporte, 37,273 rrugë) | Greedy me të gjitha anijet | 53.65 | 216 | 0 | 5,881 | 21,748 | 0 | 13.1 | 40.5 |
| | Auto (greedy i afërt, K=4) | **64.64** | **5,788** | 257 | 53 | 21,748 | 1,948 | 3.2 | 48.9 |

Parashikimi gjen mungesa reale dhe shton 241 (Kaggle) dhe 1,098 (KaggleFull) misione furnizimi. Rreshti i fundit tregon pse u modifikua algoritmi: në rrjetin real 3,330-aeroportësh, greedy që provon të 1,000 anijet për çdo mision e harxhon buxhetin e kërkimit dhe planifikon vetëm 216 misione. Kërkimi i afërt me Dijkstra të kundërt (K=4 anije kandidate) i planifikon pothuajse të gjitha, 4 herë më shpejt. Mbyllja e hub-eve anulon 2,182 plane, nga të cilat 1,948 riparohen në mënyrë inkrementale.

### Optimizimet e performancës (5–6 dhjetor 2026)

Të gjitha ndryshimet më poshtë i lënë rezultatet (misione të përfunduara/të dështuara, dorëzime, Q) **identike** në Small, Medium dhe Large, basic dhe full; ndryshon vetëm koha dhe numri i nyjeve të vizituara.

| Ndryshimi | Efekti i matur |
|---|---|
| Graf me indekse të dendura dhe vargje brinjësh në vend të hash map-eve në ciklin e brendshëm | Large: koha e planifikimit 1.22 s → 0.79 s (ekzekutime të njëpasnjëshme) |
| Gjendja e kërkimit në vargje të ripërdorshme me vula gjenerate | Kërkimi i ri fillon në O(1); pa alokime për çdo kërkim |
| Tabelat e pikave të referimit me distancat e një lokacioni pranë njëra-tjetrës; kufiri A* llogaritet një herë për lokacion | Large-full: Dijkstra 5.3 → 3.0 ms, A* 6.3 → 2.8 ms, Pareto 85 → 48 ms, tabelat 302 → 207 ms |
| Rruga e ngarkuar para afrimit në variantin me të gjitha anijet | Small-full: 23k → 15k lokacione, koha totale 288 → 117 ms; Medium-full 521 → 354 ms |
| Nënbuxhet për kërkimin Pareto | Extreme: 70,324 → 92,684 misione të përfunduara (shih më lart) |
| Totali në Large-full (mediana e 3 ekzekutimeve) | 12.4 s → 8.7 s |
| **6 dhjetor:** evidencë inkrementale gjatë ekzekutimit: kapaciteti i mbetur i rrugëve, misionet aktive për anije dhe për resurs përditësohen në çdo shtim, mbarim ose anulim plani, në vend që çdo ngjarje të skanojë të gjitha ~95k udhëtimet | Extreme full: reagimet 20.6 → 5.2 s, riparimi 14.7 → 1.0 s, ekzekutimi 47.1 → 9.9 s; Large-full 9.4 → 6.8 s |
| **6 dhjetor:** në Dijkstra/A*, brinja që nuk e përmirëson koston e fqinjit hidhet para kërkimit të kapacitetit të mbetur në hash map | Extreme: planifikimi 20.0 → 12.2 s (8.15M nyje, rezultat identik) |
| **6 dhjetor:** tabela të dendura të kostos së brinjëve për çdo vektor peshash të përdorur shpesh (pafundësi për rrugët e bllokuara), të përditësuara në vend në çdo bllokim, rikthim ose ndryshim rruge; cikli i brendshëm lexon 8 bajt për brinjë dhe rekordin e rrugës vetëm kur brinja e përmirëson fqinjin | Extreme: planifikimi 12.2 → 9.6 s; Large-full 5.9 → 5.1 s; rezultat identik |
| Totali në Extreme full | 72.6 s → 25.7 s (eksperimenti i shkallëzimit) |
| Totali në Extreme basic | 21.8 s → 12.6 s |

Një ndalim i hershëm ekzakt për kërkimin e kundërt (ndalo kur janë vendosur të gjitha lokacionet me anije të mundshme) u provua dhe u hoq: kursente më pak se 0.1% të punës dhe kushtonte rreth 90 ms në Large për shkak të skanimit të anijeve për çdo mision.

## Vlerësimi historik eksperimental

> **Shënim.** Ky seksion përshkruan versione të mëparshme të projektit (metoda BFS, pikëzimi i vjetër) dhe mbahet vetëm për të treguar si u përmirësua, p.sh. Large nga 1,142 në 4,569 misione të kryera. Numrat aktualë janë te [Krahasimet e algoritmeve (versioni aktual)](#krahasimet-e-algoritmeve-versioni-aktual).

[Protokolli](docs/experiments/final-methodology.md) regjistron kufij të barabartë kërkimi, metadatat e makinës, gjurmët SHA-256 të hyrjeve/burimit/ekzekutueshmit dhe matje sekuenciale. Të 65 ekzekutimet e planifikuara përfunduan: 24 përsëritje shkallëzimi, 36 raste topologji/farë/metodë në Small, tri metoda në rrjetin e vëzhguar dhe dy eksperimente pasigurie me 100 skenarë. Këto rezultate përdorin metodën e vjetër BFS dhe pikëzimin e mëhershëm; ato mbahen si dëshmi historike dhe nuk krahasohen numerikisht me tabelat e mësipërme.

| Paracaktimi | Lokacione | Rrugë | Misione |
|---|---:|---:|---:|
| Small | 100 | 500 | 50 |
| Medium | 1,000 | 10,000 | 500 |
| Large | 10,000 | 100,000 | 5,000 |
| Extreme | 100,000 | 1,000,000 (1,500,000 në paracaktimin aktual) | 50,000 (100,000 në paracaktimin aktual) |

| Madhësia | Metoda | Të përfunduara | Q | Mediana ms | Mediana MiB |
|---|---|---:|---:|---:|---:|
| Small | Të gjitha anijet | 36 / 50 | 60.745 | 18.55 | 4.84 |
| Small | Afër 8 | 36 / 50 | 60.734 | 14.35 | 4.85 |
| Medium | Të gjitha anijet | 19 / 500 | 53.837 | 1,844.52 | 7.56 |
| Medium | Afër 8 | 449 / 500 | 64.586 | 255.02 | 8.04 |
| Large | Të gjitha anijet | 0 / 5,000 | 55.496 | 1,361.08 | 32.58 |
| Large | Afër 8 | 1,142 / 5,000 | 56.351 | 869.53 | 34.02 |
| Extreme | Të gjitha anijet | 0 / 50,000 | 55.460 | 4,140.07 | 280.35 |
| Extreme | Afër 8 | 1,112 / 50,000 | 53.761 | 3,576.48 | 282.66 |

![Cilësia, koha dhe memoria sipas madhësive (historike)](docs/experiments/final-scaling.png)

Planifikuesi i peshuar dhe i vetëdijshëm për stokun u krahasua më pas me metodën BFS në të njëjtat hyrje. Old = `--nearby-search bfs --no-stock-check`; New = `--planner auto`. Quick përdor 2M nxjerrje dhe 10k kontrolle; extended 8M dhe 400k plus reagim ndaj ngjarjeve. Rreshtat: [weighted-nearby-comparison.csv](docs/experiments/weighted-nearby-comparison.csv).

| Madhësia | Buxheti | Old: të përfunduara / të dështuara | New: të përfunduara / të dështuara | Old Q | New Q | Old s | New s |
|---|---|---:|---:|---:|---:|---:|---:|
| Small | quick | 36 / 6 | 35 / 0 | 60.734 | 62.910 | 0.01 | 0.14 (hibrid) |
| Medium | quick | 449 / 32 | 459 / 0 | 64.586 | 65.334 | 0.17 | 0.10 |
| Large | quick | 1,142 / 44 | 4,569 / 0 | 56.351 | 65.671 | 0.70 | 0.83 |
| Extreme (50k misione) | quick | 1,112 / 23 | 9,999 / 0 | 53.761 | 55.993 | 2.77 | 3.43 |
| Large | extended | 4,136 / 369 | 4,569 / 0 | 63.999 | 65.671 | 0.53 | 1.16 |
| Extreme (50k misione) | extended | 41,067 / 3,474 | 45,379 / 0 | 63.904 | 65.537 | 6.19 | 9.81 |
| Extreme 2x | extended | 81,930 / 7,235 | 84,965 / 0 | 63.856 | 64.726 | 15.42 | 17.01 |
| Extreme 4x | extended | 75,620 / 3,388 | 73,742 / 0 | 58.190 | 58.196 | 21.96 | 19.62 |

Dështimet bien në zero në çdo madhësi dhe Q është më i lartë ose i barabartë kudo. Te 4x, buxheti fiks prej 8M nuk mjafton për 200,000 misione për asnjërën metodë.

Në dymbëdhjetë çifte topologji/farë në Small, hibridi e përmirësoi Q-në mbi bazën e vet në të dymbëdhjetat, me më shumë kohë llogaritjeje. Në 100 skenarë pasigurie në Small (vonesa 0–30%), Q mesatar ishte 55.177 për greedy dhe 59.774 për hibridin; më i keqi 51.190 dhe 55.252. Detajet: [rezultatet përfundimtare](docs/experiments/final-summary.md).

![Cilësia sipas familjeve të grafeve dhe farave](docs/experiments/final-topologies.png)

![Konvergjenca e inkumbentit hibrid](docs/experiments/final-convergence.png)

[Skenari Kaggle OpenFlights](datasets/kaggle-openflights/README.md) ka 100 lokacione dhe 3,940 lidhje të drejtuara të vëzhguara. (Këto ekzekutime historike përdornin ende pesha të njëjta për çdo rrugë; versioni aktual me distanca reale është te [Të dhënat reale](#të-dhënat-reale-kaggle-openflights).) Importi heq brinjët e pavlefshme dhe të dyfishta, zgjedh deterministikisht një nëngraf të induktuar dhe ruan burimin, licencën, hartën e ID-ve dhe checksum-et. Rrjeti i plotë ([README](datasets/kaggle-openflights-full/README.md)) mban 3,330 aeroporte dhe 37,273 lidhje unike.

### Datasetet me përmbajtje të plotë

`tools/New-Dataset.ps1 -Content full` (parazgjedhja e lëshuesit) mban planetët, rrugët dhe misionet bazë dhe shton, nga një rrjedhë e veçantë me farë:

- **Resurse:** Food, Water, Energy, Medicine, Fuel, minerale të rralla dhe materiale ndërtimi, secili me peshën e vet të rëndësisë.
- **Anije:** standarde (60%), të shpejta (25%: shpejtësi 1.5, gjysma e ngarkesës) dhe të rënda (15%: ngarkesë e dyfishtë, shpejtësi 0.8). 40% e anijeve jo të rënda kanë aftësi mjekësore, të cilën e kërkojnë misionet urgjente me Medicine.
- **Lokacione dhe rrugë:** planetë, stacione dhe poste; 1% vrima krimbi; çdo rrugë ka interval vonese.
- **Objekte:** 5 deri në 2,000 opsione ndërtimi në 9 lloje.
- **Ngjarje:** rrugë të bllokuara dhe të rikthyera, ndryshime rreziku, shkatërrim dhe defekt anijesh, rënie prodhimi, rritje popullsie, karantinë dhe rihapje, koloni të reja me rrugë dhe misione të reja (dy të tretat mjekësore).

Rezultatet aktuale për përmbajtjen e plotë janë në tabelën e [shkallëzimit](#shkallëzimi-i-pipeline-it-parazgjedhur). Dështimet vijnë nga ngjarjet pas planifikimit: anije të shkatërruara, rrugë të bllokuara dhe ndryshime normash.

## Kufizimet dhe përfundimi

Zbërthimi ofron më shumë se tri teknika thelbësisht të ndryshme dhe një modifikim të dokumentuar të planifikimit: kërkim heuristik dhe optimizim Pareto për rrugëzimin, ndërtim greedy me kalitje të simuluar për planifikimin, Branch and Bound ekzakt për instancat e vogla, rrjedhë me kosto minimale për furnizimin, programim dinamik me përafrim për zhvillimin, riparim inkremental për ngjarjet dhe një shtresë meta-optimizimi që zgjedh mes tyre. Garancitë formale vlejnë lokalisht: shtigjet më të shkurtra skalare, A* me kufij konsistentë, kërkimi Pareto (përveç kur cungohet), optimumi i B&B mbi renditjet (i verifikuar me enumerim të plotë), rrjedha mbi brinjët kandidate, knapsack-u aditiv dhe përafrimi i tij, ruajtja e rrjedhës dhe cilësia jo-zbritëse e hibridit. Optimizimi global i qytetërimit mbetet heuristik.

Kufizimet përfshijnë: përjashtim konservativ të anijeve të angazhuara gjatë riparimit, pa rimbushje karburanti, kapacitete me dritare fikse, pa riprovim automatik të çdo pune të dështuar, regjistër stoku konservativ, temperatura të kalitjes të akorduara vetëm në Small, dhe dobi/mbijetesë/pasiguri sintetike. Në Extreme planifikimi merr rreth 8.5 s nga kufiri kooperativ prej 20 s: mbeten të paplanifikuara 3.8% (basic) dhe 6.2% (full) e misioneve, të parealizueshme me flotën dhe afatet; në një makinë shumë më të ngadaltë kufiri mund ta ndalojë sërish më herët. Hyrjet shumë më të mëdha se Extreme kërkojnë buxhet proporcionalisht më të madh. Formatet e fshehura të vlerësimit dhe koeficientët zyrtarë të pikëzimit duhen përshtatur nëse jepen më vonë.

Rezultatet mbështesin reduktimin e kërkimit të shtrenjtë të kandidatëve nën kufizime resursesh, duke matur si humbjen ashtu edhe fitimin e cilësisë. Përmirësime të ardhshme: futja në orarët e anijeve të zëna, optimizim stokastik mbi skenarët dhe dobi e kalibruar, pa ndryshuar kontratën e validuar të hyrjes/ekzekutimit.
