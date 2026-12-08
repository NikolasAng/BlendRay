# BlendRay — Game Pipeline & Production Export Specification

> **Στόχος Εγγράφου:** Καθορισμός των τεχνικών προδιαγραφών μετατροπής των procedural SDF/CSG σκηνών του **BlendRay** σε game-ready polygon meshes (`native/src/exporter.cpp`). Στόχος είναι το αποτέλεσμα να εισάγεται απευθείας σε **Unreal Engine 5, Unity και Godot** χωρίς χειροκίνητο καθαρισμό στο Blender.

---

## 1. Αρχιτεκτονική Εξαγωγής Γεωμετρίας (SDF → Clean Mesh)

Το τρέχον multi-threaded Surface Nets (`buildMeshMultiThreaded`) παράγει ομαλές επιφάνειες, αλλά στρογγυλεύει ακούσια τις αιχμηρές γωνίες, τα chamfers και τις εγκοπές (`groove`). Για επαγγελματικά hard-surface game assets απαιτείται αναβάθμιση σε **Adaptive Dual Contouring (ADC) με QEF**.

### 1.1 Dual Contouring & QEF Feature Preservation
* **Hermite Data Sampling:** Σε κάθε voxel ακμή όπου εντοπίζεται αλλαγή προσήμου ($d_0 \cdot d_1 \le 0$), υπολογίζεται το ακριβές σημείο τομής $\vec{p}_i$ (via bisection/secant) και το exact SDF gradient/normal $\vec{n}_i = \nabla d(\vec{p}_i)$ με κεντρικές διαφορές ($\epsilon = 10^{-4}$).
* **Quadratic Error Function (QEF):** Για κάθε ενεργό κελί, η θέση του vertex $\vec{v}$ υπολογίζεται ελαχιστοποιώντας το σφάλμα:
  $$E(\vec{v}) = \sum_{i} \left( \vec{n}_i \cdot (\vec{v} - \vec{p}_i) \right)^2$$
  μέσω Singular Value Decomposition (SVD) με eigenvalue truncation threshold ($\tau = 0.1$) ώστε να διατηρούνται **ξυραφένιες ακμές** (90° γωνίες, chamfers, grooves) χωρίς να εκτοξεύονται τα vertices εκτός κελιού.
* **Adaptive Octree Subdivision:** Αντί για ομοιόμορφο πλέγμα παντού, τα κελιά με υψηλή καμπυλότητα επιφάνειας ($\max_{i,j} (1 - \vec{n}_i \cdot \vec{n}_j) > \theta_{\text{sharp}}$) υποδιαιρούνται τοπικά (π.χ. $128^3$ base, $256^3$ στις λεπτομέρειες), μειώνοντας τον χρόνο υπολογισμού και τη μνήμη κατά 60%.

### 1.2 Topology Optimization & Quadric Edge Collapse (Decimation)
* **Winding & Manifold Guarantee:** Αυτόματος έλεγχος συνεπούς προσανατολισμού τριγώνων (CCW), αφαίρεση degenerate triangles ($\text{Area} < 10^{-8}$) και συγκόλληση διπλών vertices.
* **Normal-Weighted Decimation (Garland-Heckbert QEM):**
  * Στόχευση συγκεκριμένου triangle budget (π.χ. `Hero Prop: 15,000 tris`, `Medium Prop: 4,000 tris`, `Small Prop: 800 tris`) ή ποσοστιαίας μείωσης (π.χ. `80% reduction`).
  * Προστασία UV seams, material boundaries και αιχμηρών γωνιών με υψηλό penalty weight κατά τη σύμπτυξη ακμών (edge collapse).
* **Smoothing Groups / Split Normals:** Υπολογισμός vertex normals με angle threshold (default $35^\circ$): κάτω από $35^\circ$ τα normals γίνονται smooth, πάνω από $35^\circ$ παράγονται crisp hard edges (MikkTSpace tangent-ready).

---

## 2. Αυτόματο UV Unwrapping & PBR Texture Baking

Για να λειτουργούν τα procedural υλικά του BlendRay (Wear, Cavity Dirt, Dual Materials, `CSG_PAINT`) μέσα σε μια game engine, εξάγονται είτε **Vertex Colors** είτε **Baked PBR Textures**.

### 2.1 Fast Box/Triplanar-Guided Chart Packing
1. Ομαδοποίηση τριγώνων σε UV islands βάσει κυρίαρχου άξονα normal ($\pm X, \pm Y, \pm Z$) και γωνίας συνοχής ($< 45^\circ$).
2. Least-Squares Conformal Maps (LSCM) ή planar projection χωρίς επικάλυψη (zero overlap).
3. **Padding / Dilation:** Υποχρεωτικό pixel bleed (4–8 pixels ανάλογα με την ανάλυση `1K / 2K / 4K`) ώστε να μην εμφανίζονται μαύρες ραφές στα mipmaps της game engine.

### 2.2 Direct-from-SDF PBR Map Baking
Για κάθε texel $(u, v)$ του baked texture, αντί να δειγματοληπτούμε το polygon mesh, ρωτάμε **απευθείας το ακριβές μαθηματικό SDF** στη 3D θέση $\vec{P}(u, v)$:
* **`_BaseColor.png` (sRGB):** Ακριβές χρώμα από `CSG_PAINT`, Dual Materials και Edge/Cavity masks.
* **`_Normal.png` (Linear, Tangent Space):** High-frequency λεπτομέρειες από το αναλυτικό SDF gradient $\nabla d(\vec{P})$ (έτσι ακόμη και ένα low-poly LOD0 mesh δείχνει να έχει τέλεια chamfers και ραφές συγκόλλησης!).
* **`_ORM.png` (Channel-Packed Linear):**
  * **R:** Ambient Occlusion (4-tap SDF AO).
  * **G:** Roughness (συμπεριλαμβανομένου του edge wear).
  * **B:** Metallic.
* **`_Emissive.png` (Optional):** Εξάγεται μόνο αν η σκηνή περιέχει emissive υλικά.

---

## 3. Αυτόματη Παραγωγή LODs & Collision Hulls

Με ένα πάτημα (`Export Game Bundle`), το BlendRay παράγει πλήρες πακέτο έτοιμο για drag-and-drop στον editor της μηχανής:

| Επίπεδο | Στόχος Πολυγώνων | Χρήση στη Game Engine |
|---|---|---|
| **`LOD0`** | 100% Target Budget (π.χ. 8k tris) | Κοντινή προβολή παίκτη + Full 2K PBR Maps |
| **`LOD1`** | 45% του LOD0 (~3.6k tris) | Μεσαία απόσταση (10–25m) |
| **`LOD2`** | 18% του LOD0 (~1.4k tris) | Μακρινή απόσταση (25m+) |
| **`UCX_Collision`** | < 128 tris (Convex Hulls) | Αυτόματη δημιουργία convex hulls ανά κύριο `SHAPE_GROUP` (QuickHull algorithm) με πρόθεμα `UCX_` για άμεση αναγνώριση από Unreal/Godot. |

---

## 4. Engine Export Presets (Scale, Axes & Pivots)

Ο χρήστης επιλέγει από ένα dropdown τον προορισμό και το exporter αναλαμβάνει αυτόματα τους μετασχηματισμούς συντεταγμένων:

| Παράμετρος | Unreal Engine 5 (`.glb` / `.fbx`) | Unity (`.glb` / `.obj`) | Godot 4 (`.glb`) |
|---|---|---|---|
| **Μονάδα Μέτρησης** | Centimeters (`1 BlendRay unit = 100 cm`) | Meters (`1 unit = 1 m`) | Meters (`1 unit = 1 m`) |
| **Άξονας Ύψους (Up)** | Z-Up (Αυτόματη μετατροπή Y→Z) | Y-Up (Left-Handed) | Y-Up (Right-Handed `-Z` forward) |
| **Default Pivot** | Bottom-Center (Βάση αντικειμένου στο `(0,0,0)`) | Bottom-Center ή Custom Pivot | Bottom-Center ή Custom Pivot |
| **Hierarchy Mode** | Merged Static Mesh ή Split Subgroups (για κινούμενα μέρη/FK) | Prefab Hierarchy per `SHAPE_GROUP` | Node3D Hierarchy per `SHAPE_GROUP` |

---

## 5. Δομή Εξαγόμενου Φακέλου (`Export Game Bundle`)

Όταν ο developer εξάγει ένα asset (π.χ. `SciFi_Generator`), δημιουργείται καθαρή δομή φακέλου:

```text
SciFi_Generator_Bundle/
├── SM_SciFi_Generator.glb          # Περιέχει LOD0, LOD1, LOD2, UCX_Collision & Material Slots
├── Textures/
│   ├── T_SciFi_Generator_BaseColor.png
│   ├── T_SciFi_Generator_Normal.png
│   └── T_SciFi_Generator_ORM.png
└── SciFi_Generator.blendray        # Το source SDF project για μελλοντικές αλλαγές
```

---

## 6. Κριτήρια Αποδοχής Ποιότητας (Export QA Checklist)

Πριν θεωρηθεί ολοκληρωμένη η Φάση 5 του export pipeline, κάθε εξαγόμενο `.glb` πρέπει να περνά τους εξής ελέγχους:
1. **Zero Non-Manifold Edges:** Έλεγχος τοπολογίας πριν την εγγραφή στο δίσκο.
2. **Normal Map Parity:** Το low-poly `LOD0` με το baked `_Normal.png` πρέπει να αποδίδει οπτικά σχεδόν ταυτόσημα με το Model Mode viewport του BlendRay.
3. **Sub-3 Second Export:** Η πλήρης διαδικασία (ADC Meshing + Decimation + UV + 2K PBR Bake + `.glb` write) να ολοκληρώνεται σε κάτω από 3 δευτερόλεπτα σε πολυπύρηνη CPU.