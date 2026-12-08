# BlendRay — Agent Workflow & Shader Guardrails

> **Σκοπός Εγγράφου:** Αυτό το αρχείο αποτελεί το δεσμευτικό εγχειρίδιο κανόνων (System Guardrails) για κάθε AI Coding Assistant που εργάζεται στο αποθετήριο `G:\RayField\native\`. Στόχος του είναι η αποτροπή shader bugs, memory alignment σφαλμάτων, ασυμφωνιών GPU/CPU και περιττής κατανάλωσης quota.

---

## 1. Ο Χρυσός Κανόνας: Απόλυτη Συμφωνία GPU ↔ CPU (SDF Parity)

Το BlendRay αξιολογεί τα Signed Distance Fields σε **δύο** ανεξάρτητα σημεία:
1. **GPU Compute Shader (`native/shaders/pathtracer.comp`):** Rendering, σκιές, AO, normals, path tracing.
2. **CPU Mirror (`native/src/exporter.cpp`):** Ray-picking (`pickRayCpu`) και Surface Nets mesh extraction (`buildMeshMultiThreaded`).

### Δεσμευτική Οδηγία:
* **Ποτέ** μην τροποποιείς primitive SDF, boolean operator (`comb`), group stack ή domain modifier (`mirror`, `array`, `taper`, `twist`, `bend`, `shell`, `hole`) μόνο στον έναν από τους δύο.
* Κάθε μαθηματική αλλαγή στο `pathtracer.comp` **πρέπει** να συνοδεύεται στην ίδια συνεδρία από την ακριβή αντίστοιχη υλοποίηση στο `exporter.cpp`.
* Αν ένα χαρακτηριστικό (π.χ. *Slice Plane* ή *X-Ray Opacity*) αφορά αποκλειστικά την οπτικοποίηση στο viewport και δεν πρέπει να επηρεάζει το exported mesh, αυτό πρέπει να τεκμηριώνεται ρητά με σχόλιο `// VIEWPORT-ONLY: Excluded from CPU exporter`.

---

## 2. Κανόνες Δεδομένων & GPU SSBO Alignment (`GpuShape`)

Ο πίνακας `ShapeBuffer` (binding `1`) μεταφέρει δεδομένα από τη C++ στον OpenGL 4.6 Compute Shader. Οποιοδήποτε λάθος στο memory layout προκαλεί αθόρυβα οπτικά σφάλματα ή crashes στον driver.

* **Αυστηρό `std430` / `vec4` Packing:** Η δομή `GpuShape` (`native/src/scene.h`) είναι ευθυγραμμισμένη σε πολλαπλάσια των 16 bytes (`alignas(16)`).
* **Μηδενικό `vec3` στον SSBO:** Μην προσθέτεις ποτέ γυμνά `vec3`, `bool` ή `int` εκτός των συσκευασμένων `vec4` slots. Χρησιμοποίησε τα ελεύθερα components (`w`, `z`, κ.λπ.) υπαρχόντων `vec4` ή πρόσθεσε ολόκληρο νέο `vec4` τόσο στο C++ `struct GpuShape` όσο και στο GLSL `struct GpuShape`.
* **Ενημέρωση Culling (`estimateBoundR`):** Κάθε νέο primitive ή modifier που αυξάνει τον όγκο του σχήματος (π.χ. `shell`, `chamfer`, `taper`, `array`) **πρέπει** να ενημερώνει τη συνάρτηση `estimateBoundR()` (`scene.h`), αλλιώς το bounding-sphere culling θα «κόβει» κομμάτια του σχήματος στην οθόνη.
* **Όρια Στοίβας & Buffer:** Πριν αυξήσεις το `MAX_GPU_SHAPES` (τρέχον: `512`) ή το βάθος ομάδων (`stk[4]` σε `pathtracer.comp` και `exporter.cpp`), έλεγξε τη χρήση registers του compute shader ώστε να μην πέσουν τα occupancy/FPS στην target GPU (AMD RX 7600).

---

## 3. Κανόνες Απόδοσης Compute Shader (`pathtracer.comp`)

Ο `pathtracer.comp` εκτελείται σε `8×8×1` workgroups για κάθε pixel και κάθε bounce.

* **Αποφυγή Δυναμικών Βρόχων & Divergent Branching:** Όπου είναι δυνατόν, προτίμησε branchless μαθηματικά (`mix`, `step`, `clamp`, `smoothstep`) αντί για βαριά `if/else` μέσα στο `mapDist()`.
* **Model Mode vs Render Mode:**
  * Στο **Model Mode (`uModelMode == 1`)**, προτεραιότητα έχει η ακαριαία απόκριση (**60+ FPS** στο viewport). Ακριβοί υπολογισμοί (π.χ. multi-tap volumetric scattering, 6-tap curvature wear) πρέπει να έχουν fast-path preview στο Model Mode και πλήρη ακρίβεια στο **Render Mode (`uModelMode == 0`)**.
* **Συνέπεια Τερματισμού Raymarch:** Μην αλλάζεις τις σταθερές `march()` (`maxT`, `eps`, `step multiplier`) χωρίς να ελέγξεις τόσο λεπτά τοιχώματα (`shell < 0.01`) όσο και μεγάλες αποστάσεις για artifacts (over-stepping / banding).

---

## 4. Κανόνες UI & HiDPI (`ui.cpp` / Dear ImGui)

* **Απαγόρευση Hardcoded Pixel Offsets:** Κάθε θέση, μέγεθος κουμπιού, padding ή πλάτος panel πρέπει να πολλαπλασιάζεται με το `uiScale` ή να υπολογίζεται δυναμικά μέσω `ImGui::GetContentRegionAvail()` και `ImGui::CalcTextSize()`.
* **Μη Καταστροφικό Undo/Redo:** Κάθε ενέργεια χρήστη που τροποποιεί το `SceneState::ops` (προσθήκη, διαγραφή, μετακίνηση, αλλαγή παραμέτρου, group/ungroup) **πρέπει** να καλεί το snapshot mechanism του `undoStack` μόνο **μία φορά** ανά ολοκληρωμένη ενέργεια (π.χ. στο release του gizmo drag, όχι σε κάθε frame κατά τη διάρκεια του drag).
* **Κατάσταση Interactive Preview:** Κατά τη διάρκεια ενεργού drag σε gizmo, slider ή περιστροφής κάμερας, πρέπει να ενεργοποιείται το interactive flag ώστε ο path tracer να μηδενίζει καθαρά το `m_accumTex` και να μη δημιουργεί ghosting.

---

## 5. Πρωτόκολλο Εκτέλεσης Εργασιών (AI Session Checklist)

Πριν γράψεις οποιονδήποτε κώδικα σε νέα συνεδρία, ακολούθησε αυστηρά τα εξής 5 βήματα:

1. **Scope Lock:** Επιβεβαίωσε ποιο **ένα** feature υλοποιείται. Μην τροποποιείς άσχετα αρχεία.
2. **Impact Analysis:** Δήλωσε σε 3-4 γραμμές ποια αρχεία θα αλλάξουν (π.χ. `scene.h`, `pathtracer.comp`, `exporter.cpp`, `ui.cpp`) και αν επηρεάζεται το `GpuShape` layout.
3. **Incremental Implementation:**
   * Βήμα Α: Δομές δεδομένων (`scene.h`) & Serialization.
   * Βήμα Β: Μαθηματικά SDF (`pathtracer.comp` + `exporter.cpp`).
   * Βήμα Γ: UI / Gizmo / Shortcuts (`ui.cpp`, `main.cpp`).
4. **Build & Compiler Check:** Εκτέλεσε build (`cmake --build`) και βεβαιώσου ότι δεν υπάρχουν **καθόλου** νέα compiler warnings ή OpenGL shader compilation/linking errors.
5. **Clean Commit:** Μόλις επιβεβαιωθεί ότι το feature δουλεύει και δεν έσπασε το picking ή το mesh export, προχώρα σε καθαρό `git commit` με περιγραφικό μήνυμα (π.χ. `feat(gizmo): add surface-drag free trackball rotation`).