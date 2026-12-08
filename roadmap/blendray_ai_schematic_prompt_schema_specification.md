# BlendRay — AI Schematic Prompt & Schema Specification

> **Στόχος Εγγράφου:** Καθορισμός του επίσημου πρωτοκόλλου (JSON Schema, Design Heuristics, System Prompts και C++ Deterministic Validator) για τη μελλοντική γεννήτρια **AI Schematics** του **BlendRay**. Σκοπός είναι το AI να παράγει επαγγελματικά, 100% επεξεργάσιμα, game-ready SDF/CSG assets έτοιμα για εισαγωγή σε Unreal Engine 5, Unity και Godot.

---

## 1. Αρχιτεκτονική AI Asset Synthesis (Closed-Loop Pipeline)

Αντί το AI να παράγει ακατέργαστα polygon meshes χωρίς τοπολογία, παράγει ένα **ιεραρχικό CSG/SDF δέντρο** στο native `.blendray` JSON format.

```
[Text Prompt / Concept Image]
        │
        ▼
┌────────────────────────────────────────┐
│ Stage 1: Architectural Planner (LLM)   │ ──► Bounding box, Subgroups, Pivots
└────────────────────────────────────────┘
        │
        ▼
┌────────────────────────────────────────┐
│ Stage 2: CSG & Detail Synthesizer (LLM)│ ──► Primitives, Booleans, Arrays, Splines
└────────────────────────────────────────┘
        │
        ▼
┌────────────────────────────────────────┐
│ Stage 3: C++ Deterministic Validator   │ ──► Έλεγχος επαφής (no floating parts),
└────────────────────────────────────────┘     GPU budget, valid CSG bounds, Auto-Fix
        │
        ▼
┌────────────────────────────────────────┐
│ Stage 4: VLM Visual Critique Loop      │ ──► 3-angle Model Mode render ──► Vision LLM
└────────────────────────────────────────┘     διορθώνει αναλογίες & λεπτομέρειες
        │
        ▼
[Interactive .blendray Scene + One-Click .GLB Game Bundle]
```

---

## 2. Αυστηρό JSON Schematic Schema (`ai_schematic_v1`)

Κάθε παραγόμενο asset πρέπει να συμμορφώνεται αυστηρά με το παρακάτω schema ώστε να φορτώνεται χωρίς σφάλματα από τον C++ parser:

```json
{
  "$schema": "https://blendray.dev/schemas/ai_schematic_v1.json",
  "meta": {
    "assetName": "SciFi_Pressure_Valve",
    "category": "Industrial_Props",
    "style": "HardSurface_Stylized",
    "targetDimensionsMeters": [0.80, 1.10, 0.65],
    "recommendedTriangleBudget": 6500
  },
  "palette": {
    "mat_housing": { "albedo": [0.22, 0.25, 0.29], "metallic": 0.85, "roughness": 0.38, "wear": 0.45 },
    "mat_brass":   { "albedo": [0.82, 0.62, 0.24], "metallic": 0.95, "roughness": 0.24, "wear": 0.20 },
    "mat_rubber":  { "albedo": [0.08, 0.08, 0.09], "metallic": 0.00, "roughness": 0.78, "wear": 0.10 },
    "mat_accent":  { "albedo": [0.88, 0.32, 0.08], "metallic": 0.15, "roughness": 0.35, "wear": 0.55 }
  },
  "root": {
    "id": "root_valve",
    "type": "SHAPE_GROUP",
    "pivot": [0.0, 0.0, 0.0],
    "children": [
      {
        "id": "grp_main_body",
        "type": "SHAPE_GROUP",
        "tags": ["body", "static"],
        "pivot": [0.0, 0.55, 0.0],
        "children": [
          {
            "id": "body_core",
            "type": "SHAPE_CYLINDER",
            "csgOp": "CSG_UNION",
            "blendK": 0.015,
            "chamfer": 0.012,
            "weldSeam": 0.008,
            "material": "mat_housing",
            "pos": [0.0, 0.55, 0.0],
            "rot": [0.0, 0.0, 0.0],
            "size": [0.18, 0.42, 0.18]
          },
          {
            "id": "flange_bolts",
            "type": "SHAPE_HEXPRISM",
            "csgOp": "CSG_UNION",
            "blendK": 0.004,
            "material": "mat_brass",
            "pos": [0.14, 0.94, 0.0],
            "size": [0.018, 0.02, 0.018],
            "modifiers": { "arrayMode": 2, "arrayCount": 8 }
          },
          {
            "id": "cooling_slots",
            "type": "SHAPE_BOX",
            "csgOp": "CSG_SUBTRACT",
            "chamfer": 0.005,
            "dualMaterialCut": "mat_brass",
            "pos": [0.0, 0.55, 0.16],
            "size": [0.11, 0.015, 0.05],
            "modifiers": { "arrayMode": 1, "arrayCount": 5, "arrayStep": [0.0, 0.05, 0.0] }
          }
        ]
      },
      {
        "id": "grp_handwheel",
        "type": "SHAPE_GROUP",
        "tags": ["interactive", "fk_joint"],
        "pivot": [0.0, 0.65, 0.24],
        "children": [
          {
            "id": "wheel_rim",
            "type": "SHAPE_TORUS",
            "csgOp": "CSG_UNION",
            "material": "mat_accent",
            "pos": [0.0, 0.65, 0.24],
            "rot": [90.0, 0.0, 0.0],
            "size": [0.16, 0.022, 0.16]
          }
        ]
      }
    ]
  }
}
```

---

## 3. Design Heuristics & Game-Asset Rules (Ταΐζονται στο LLM)

Για να ξεχωρίζουν τα παραγόμενα schematics από ερασιτεχνικά 3D blockouts, το AI υποχρεούται να εφαρμόζει τους εξής κανόνες βιομηχανικού και game design:

1. **Κανόνας 70 / 25 / 5 (Silhouette & Detail Hierarchy):**
   * **70% Primary Forms:** Μεγάλοι, καθαροί όγκοι που ορίζουν τη σιλουέτα από απόσταση.
   * **25% Secondary Forms:** Φλάντζες, προστατευτικά κάγκελα, αυλακώσεις (`CSG_SUBTRACT` / `Groove`), εξαερισμοί.
   * **5% Tertiary Micro-Details:** Πριτσίνια, βίδες (`Radial/Linear Arrays`), καλώδια (`3/4-Point Bezier Splines`), ραφές συγκόλλησης (`weldSeam`).
2. **Απαγόρευση «Κοφτερών» Ψηφιακών Ακμών:**
   * Κανένα hard-surface shape δεν επιτρέπεται να έχει `rnd == 0.0` και `chamfer == 0.0`. Ελάχιστο edge bevel `0.003m–0.015m` ώστε να πιάνει specular highlights στο path tracing και στο normal map baking.
3. **Λειτουργική Ομαδοποίηση για Animation (FK-Ready Pivots):**
   * Κινούμενα μέρη (πόρτες, τροχοί, κάννες, μοχλοί, άκρα) τοποθετούνται πάντα σε ξεχωριστό `SHAPE_GROUP` με `pivot` τοποθετημένο ακριβώς πάνω στον άξονα περιστροφής και tag `"fk_joint"`.
4. **Πραγματική Κλίμακα (Metric Consistency):**
   * $1.0\text{ unit} = 1.0\text{ meter}$. Η βάση κάθε στατικού prop ακουμπά αυστηρά στο επίπεδο $Y = 0.0$.

---

## 4. C++ Deterministic Validator & Auto-Fixer (`ai_validator.cpp`)

Πριν εμφανιστεί οποιοδήποτε AI schematic στον χρήστη, εκτελείται ένα γρήγορο C++ validation pass (< 5ms) που διορθώνει αυτόματα συνηθισμένα λάθη των LLMs:

| Έλεγχος (Rule) | Μηχανισμός Εντοπισμού | Αυτόματη Διόρθωση (Auto-Fix) |
|---|---|---|
| **1. GPU Budget Guard** | Υπολογισμός συνολικών flattened primitives μετά τα arrays (`flattenScene()`). | Αν `count > MAX_GPU_SHAPES`, μειώνει αυτόματα τα `arrayCount` των tertiary details (βίδες/γρίλιες). |
| **2. Zero/Negative Size** | Έλεγχος `size.x <= 0 || size.y <= 0 || size.z <= 0`. | Clamp σε ελάχιστο ασφαλές όριο `0.002m`. |
| **3. Floating Island Check** | Δειγματοληψία SDF ($d_{\text{parent}}$) στο κέντρο και στα 6 άκρα του bounding box κάθε child `CSG_UNION`. Αν $d_{\text{parent}} > 0.02\text{m}$, το κομμάτι αιωρείται. | Μετακινεί το child κατά $-\nabla d_{\text{parent}} \cdot (d_{\text{parent}} - 0.005)$ ώστε να «κουμπώσει» φυσικά πάνω στο κυρίως σώμα. |
| **4. Empty Subtract Check** | Έλεγχος αν ένα `CSG_SUBTRACT` shape τέμνει όντως θετικό όγκο ($d_{\text{existing}} < 0$). | Αν βρίσκεται εκτός σώματος, το προβάλλει πάνω στην πλησιέστερη επιφάνεια ή το αφαιρεί ως dead op. |
| **5. Ground Alignment** | Εύρεση του ελάχιστου $Y_{\min}$ ολόκληρου του μοντέλου. | Μετατόπιση του `root` κατά $-Y_{\min}$ ώστε το asset να πατάει τέλεια στο $Y = 0$. |

---

## 5. Master System Prompt Template (Stage 1 & 2)

```text
You are the Principal 3D Technical Artist for BlendRay, a native SDF/CSG modeling studio.
Your task is to generate a valid JSON schematic conforming strictly to `ai_schematic_v1`.

CRITICAL ENGINEERING CONSTRAINTS:
1. Scale: 1.0 unit = 1.0 meter. Base of the asset MUST rest at Y = 0.0.
2. Construction: Build from large primary forms (70%), add functional subtractions/grooves (25%), and finish with arrayed fasteners/splines (5%).
3. Edge Quality: NEVER leave sharp 90-degree edges; always apply subtle `rnd` or `chamfer` (0.004 to 0.02) so light catches the bevels.
4. Structural Integrity: Every `CSG_UNION` child MUST physically intersect its parent volume. Every `CSG_SUBTRACT` MUST pierce an existing solid volume.
5. Articulation: Place any movable sub-assembly (wheels, hatches, turrets, levers) inside its own `SHAPE_GROUP` with an exact rotational `pivot` and `"fk_joint"` tag.
6. Output ONLY valid JSON without markdown commentary outside the JSON block.
```

---

## 6. Commercial Differentiators για Game Studios (Pro Tier Features)

Όταν ενσωματωθεί αυτό το module, το BlendRay θα προσφέρει 3 εργαλεία που δεν υπάρχουν πουθενά αλλού στην αγορά:

1. **«Generate 6 Variants» (Parametric Kitbashing):**
   * Ο developer επιλέγει ένα έτοιμο schematic και πατάει *Generate Variants*. Το AI διατηρεί την παλέτα υλικών, τις συνδέσεις και το art style, αλλά παράγει 6 διαφορετικές διαμορφώσεις (π.χ. *Heavy, Compact, Damaged, Twin-Core, Armored, Exposed*) έτοιμες για μαζικό export σε `.glb`.
2. **«Style-Lock Reference»:**
   * Ο χρήστης φορτώνει 1–3 υπάρχοντα `.blendray` αρχεία του παιχνιδιού του ως *Style Context*. Ο parser εξάγει αυτόματα τα στατιστικά του (μέσο πάχος chamfers, κυρίαρχα primitives, παλέτα, αναλογίες) και τα δίνει στο LLM ώστε κάθε νέο AI prop να δείχνει φτιαγμένο από τον ίδιο 3D artist.
3. **«Sketch-to-CSG Overpaint»:**
   * Ο χρήστης κάνει ένα πρόχειρο blockout με 3 κυλίνδρους και 2 κουτιά, το στέλνει στο VLM με το prompt *"Μετάτρεψέ το σε sci-fi γεννήτρια πλάσματος διατηρώντας ακριβώς αυτές τις διαστάσεις"*, και το AI χτίζει τις λεπτομέρειες ακριβώς πάνω στον σκελετό του χρήστη.