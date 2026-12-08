# BlendRay — Procedural Shader & Weathering Bible

> **Στόχος Εγγράφου:** Καθορισμός των μαθηματικών προτύπων και της αρχιτεκτονικής shading του **BlendRay** (`native/shaders/pathtracer.comp`). Αξιοποιώντας το γεγονός ότι η γεωμετρία είναι **Signed Distance Field (SDF)**, παράγουμε φωτορεαλιστικά υλικά, φθορές (weathering) και ραφές συγκόλλησης **χωρίς κανένα UV unwrapping**, τα οποία μεταφέρονται αυτούσια και στο Game Export (`GAME_PIPELINE_AND_EXPORT_SPEC.md`).

---

## 1. Η Υπεροχή των SDF Υλικών έναντι των Polygon Shaders

Στα κλασικά polygon προγράμματα, για να βρεις πού υπάρχει μια αιχμηρή ακμή, μια βαθιά εσοχή ή η ένωση δύο κομματιών, απαιτείται ακριβό baking σε texture maps. Στο BlendRay, το πεδίο αποστάσεων $d(\vec{p})$ γνωρίζει ανά πάσα στιγμή την ακριβή γεωμετρία του χώρου γύρω από κάθε σημείο $\vec{p}$:

1. **Μηδενικό UV Stretching:** Όλα τα μοτίβα υπολογίζονται σε object-local ή world-space 3D συντεταγμένες.
2. **Αυτόματη Αντίδραση σε CSG Αλλαγές:** Αν μετακινήσεις μια βίδα ή ανοίξεις μια τρύπα (`CSG_SUBTRACT`), η βρωμιά στις εσοχές (cavity dirt) και οι ραφές συγκόλλησης (weld seams) ενημερώνονται **σε πραγματικό χρόνο**.

---

## 2. SDF Curvature & Cavity Engine (Wear & Tear — Feature #38)

Στο hit point $\vec{p}$ με επιφανειακό normal $\vec{n}$, υπολογίζουμε το **Laplacian του SDF** ($\nabla^2 d$) μέσω συμμετρικών διαφορών 6 σημείων σε απόσταση $\epsilon_c$ (controlled by `wearScale`):

$$
\kappa(\vec{p}) = \frac{1}{\epsilon_c^2} \left( \sum_{i=1}^{3} \left[ d(\vec{p} + \epsilon_c \vec{e}_i) + d(\vec{p} - \epsilon_c \vec{e}_i) \right] - 6 \, d(\vec{p}) \right)
$$

* **Edge Wear Mask ($\kappa > 0$ — Κυρτές Ακμές):** Όταν $\kappa(\vec{p}) > \tau_{\text{edge}}$, βρισκόμαστε σε εξωτερική γωνία ή chamfer. Πολλαπλασιάζουμε το $\kappa$ με 3D FBM noise ώστε η φθορά να μην είναι ομοιόμορφη γραμμή, αλλά φυσικό ξεφλούδισμα μπογιάς που αποκαλύπτει το γυμνό μέταλλο (`metallic = 0.95`, `roughness = 0.22`).
* **Cavity Dirt / Grime Mask ($\kappa < 0$ — Κοιλότητες & Εσοχές):** Όταν $\kappa(\vec{p}) < -\tau_{\text{cav}}$, βρισκόμαστε σε εσωτερική γωνία, groove ή εγκοπή. Σε συνδυασμό με το 4-tap Ambient Occlusion (`calcAO`), συσσωρεύεται σκόνη, σκουριά ή λάδι μηχανής (`roughness = 0.85`, χαμηλότερο albedo).
* **Dual-Tier Execution (Performance Rule):**
  * **Model Mode (`uModelMode == 1`):** Γρήγορη προσέγγιση 3-tap normal variance για σταθερά 60+ FPS.
  * **Render Mode (`uModelMode == 0`) & PBR Baker:** Πλήρης 6-tap Laplacian + multi-octave 3D noise.

---

## 3. Procedural CSG Weld Seams & Contact Bands (Feature #23 / #36)

Ένα από τα πιο εντυπωσιακά χαρακτηριστικά που μπορεί να προσφέρει ένα CSG εργαλείο είναι η **αυτόματη δημιουργία ραφών συγκόλλησης (weld beads)** ή **λαστιχένιων τσιμουχών** ακριβώς στη γραμμή τομής δύο primitives.

### 3.1 Μαθηματικός Εντοπισμός Τομής (`d1` και `d2`)
Κατά την αξιολόγηση μιας boolean ένωσης `CSG_UNION` ανάμεσα σε ένα συσσωρευμένο σώμα $d_1$ και ένα νέο primitive $d_2$:

$$
\text{seamProx} = \exp\left( -\frac{d_1^2 + d_2^2}{w_{\text{seam}}^2} \right)
$$

Η συνάρτηση $\text{seamProx}$ παίρνει τιμή $1.0$ **ακριβώς** πάνω στην καμπύλη επαφής ($d_1 = 0 \land d_2 = 0$) και μηδενίζεται ομαλά σε απόσταση $w_{\text{seam}}$.

### 3.2 Γεωμετρικό & Material Displacement
* **Weld Bead Geometry:** Προσθέτουμε περιοδικό ripple κατά μήκος της τομής:
  $$\Delta d_{\text{weld}} = -h_{\text{weld}} \cdot \text{seamProx} \cdot \left(0.6 + 0.4 \sin(\omega \cdot \text{arcPhase})\right)$$
  δημιουργώντας ανάγλυφα «λέπια» ηλεκτροσυγκόλλησης (TIG/MIG weld) χωρίς ο χρήστης να τοποθετήσει ούτε ένα επιπλέον stroke.
* **Heat Tint (Θερμική Αλλοίωση Μετάλλου):** Σε ακτίνα $2.5 \times w_{\text{seam}}$ γύρω από τη συγκόλληση, το albedo παίρνει διακριτική ιριδίζουσα απόχρωση θερμότητας (χρυσαφί → βιολετί → μπλε) χαρακτηριστική συγκολλημένου ατσαλιού/τιτανίου.

---

## 4. Triplanar Micro-Detail & Anisotropic Brushed Metal

Για να αποκτήσουν τα αντικείμενα μικρο-υφή (micro-roughness & bump) χωρίς UVs:

1. **Object-Space Triplanar Mapping:**
   * Μετασχηματίζουμε το hit point $\vec{p}$ και το normal $\vec{n}$ στον **τοπικό χώρο του stroke** ($\vec{q}_{\text{local}}$) ώστε η υφή να ακολουθεί το αντικείμενο όταν κινείται ή περιστρέφεται (μηδενικό "swimming" στο animation/FK).
   * Υπολογίζουμε triplanar blend weights: $\vec{w} = \frac{|\vec{n}_{\text{local}}|^4}{\sum |\vec{n}_{\text{local}}|^4}$ για καθαρές μεταβάσεις χωρίς θολούρα.
2. **Normal Perturbation (Analytical Bump):** Αντί για ακριβό 3D finite-difference bump mapping, χρησιμοποιούμε analytical gradient 3D Simplex/Worley noise για micro-scratches, χυτοσίδηρο (cast iron), σφυρήλατο μέταλλο ή δέρμα.
3. **Anisotropic Brushed Metal:** Υπολογισμός εφαπτομενικών διανυσμάτων $\vec{T}, \vec{B}$ γύρω από τον τοπικό άξονα συμμετρίας (ιδανικό για κυλίνδρους, κάννες, δακτυλίους) με elongated GGX distribution ($\alpha_x \neq \alpha_y$) για χαρακτηριστικές μεταλλικές αντανακλάσεις τόρνου.

---

## 5. Dual Materials System (Feature #36)

Κάθε `GpuShape` μπορεί να φέρει δευτερεύον υλικό (`mat2`) που αναμειγνύεται μέσω ενός `blendMask` $\in [0, 1]$ επιλεγμένου από 4 modes:

| Blend Mode | Μαθηματική Συνθήκη | Χρήση Παραγωγής |
| :--- | :--- | :--- |
| **`0: CSG_CUT_INTERIOR`** | $d_{\text{sub}} > -\epsilon$ (ενεργοποιείται μόνο στις εσωτερικές επιφάνειες που έκοψε ένα `CSG_SUBTRACT`) | Εξωτερικά βαμμένο armor + γυμνό γυαλιστερό μέταλλο/χαλκός στις εσωτερικές τομές. |
| **`1: SLOPE_TOP_COAT`** | $\text{smoothstep}(\theta_0, \theta_1, \vec{n}_{\text{world}} \cdot \vec{y})$ | Χιόνι, σκόνη, βρύα ή ξεθώριασμα από τον ήλιο στις πάνω επιφάνειες. |
| **`2: CURVATURE_WEAR`** | Συνδυασμός $\kappa(\vec{p})$ + 3D FBM | Βαμμένη επιφάνεια (`mat1`) + εκτεθειμένο υπόστρωμα/σκουριά (`mat2`) στις ακμές. |
| **`3: HEIGHT_GRADIENT`** | $\text{smoothstep}(y_{\min}, y_{\max}, q_{\text{local}}.y)$ | Λάσπη στη βάση οχημάτων, οξείδωση κοντά στο έδαφος, ενεργειακό glow στις άκρες. |

---

## 6. Volumetric & Subsurface Scattering (Feature #37)

Αναβάθμιση του υπάρχοντος 1-tap SSS σε φυσικά ακριβές **Random-Walk Subsurface Scattering** για οργανικά μοντέλα, κερί, νεφρίτη, γαλακτερό γυαλί και ημιδιαφανή πλαστικά:

* **Παράμετροι Υλικού:**
  * `sssRadius` ($\vec{\sigma}_t^{-1}$ σε RGB, π.χ. `[0.018, 0.006, 0.003]` για ανθρώπινο δέρμα — βαθύτερη διείσδυση του κόκκινου).
  * `sssPhaseG` ($g \in [-0.9, 0.9]$ Henyey-Greenstein phase asymmetry).
* **Αλγόριθμος (Render Mode):**
  * Όταν μια ακτίνα εισέρχεται σε SDF με `sssWeight > 0`, εκτελείται random walk εντός του αρνητικού πεδίου ($d(\vec{p}) < 0$) με βήμα δειγματοληψίας $-\ln(\xi) / \sigma_t$ και εκτροπή κατεύθυνσης κατά Henyey-Greenstein μέχρι η ακτίνα να εξέλθει από την επιφάνεια ($d(\vec{p}) \ge 0$), όπου δειγματοληπτείται ο άμεσος φωτισμός (Direct Sun/Area Light NEE).
  * **Model Mode Fast-Path:** Χρήση multi-tap exponential transmittance along normal + light direction για 60 FPS preview χωρίς θόρυβο.

---

## 7. Κανόνες Διατήρησης Οπτικής Ταυτότητας (Visual Consistency)

1. **Energy Conservation:** Το συνολικό specular + diffuse + transmission albedo δεν πρέπει ποτέ να υπερβαίνει το `1.0` ώστε να αποφεύγονται "fireflies" (καμένα λευκά pixels) στον progressive path tracer.
2. **Shader Uniform & Struct Budget:** Όλες οι παράμετροι του `mat2`, του `wearAmount` και του `weldSeam` συσκευάζονται σε **δύο επιπλέον `vec4`** στο `GpuShape` (ανεβάζοντας το struct από `21 × vec4` σε `23 × vec4 = 368 bytes`, πλήρως ευθυγραμμισμένο κατά `std430`).