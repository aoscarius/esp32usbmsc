# FAT12 vs FAT16 Key Differences
## 1. Maximum Number of Clusters

### FAT12
* FAT entry size: 12 bits → max 4096 clusters theoretical.
* Valid cluster range: 0x002 – 0xFEF.
* Reserved: 0xFF0 – 0xFF6.
* EOF: 0xFF7 – 0xFFF.
* Usable clusters: ≈ 4084.

### FAT16
* FAT entry size: 16 bits → max 65536 clusters theoretical.
* Valid cluster range: 0x0002 – 0xFFEF.
* EOF: 0xFFF8 – 0xFFFF.
* Usable clusters: ≈ 65524.

## 2. Typical Cluster Sizes

### FAT12
* 512 bytes, 1 KB, 2 KB, up to 4 KB max.
* Optimized for floppy disks and very small media.

### FAT16
* 2 KB, 4 KB, 8 KB, 16 KB, 32 KB.
* Larger disks → larger cluster sizes.

## 3. Volume Size Limits

### FAT12
* Minimum: ~360 KB (small floppy).
* Maximum: ~16 MB (with 4 KB clusters).
* Used only for floppy disks and partitions <16 MB.

### FAT16
* Minimum: ~16 MB (below this, OS usually forces FAT12).
* Maximum: ~2 GB (with 32 KB clusters).
* Some non-standard variants go up to 4 GB (not always mountable).

## 4. FAT Type Decision Rule
* If clusters < 4085 → filesystem = FAT12.
* If clusters ≥ 4085 → filesystem = FAT16.
* Windows uses this rule when formatting.

## 5. Typical Media
* FAT12 → floppy disks (360 KB, 720 KB, 1.2 MB, 1.44 MB, 2.88 MB).
* FAT16 → small hard disks and partitions (16 MB – 2 GB).

## 6. Windows Compatibility

* Windows will not mount:
  * FAT12 volumes > 16 MB.
  * FAT16 volumes > 2 GB.
* FAT12 requires cluster size ≤ 4 KB.
* FAT16 requires cluster size ≤ 32 KB.

## Summary Table
| Feature              | FAT12         | FAT16            |
| -------------------- | ------------- | ---------------- |
| FAT entry size       | 12 bits       | 16 bits          |
| Max usable clusters  | ~4084         | ~65524           |
| Typical cluster size | 512 B – 4 KB  | 2 KB – 32 KB     |
| Min volume size      | ~360 KB       | ~16 MB           |
| Max volume size      | ~16 MB        | ~2 GB            |
| EOF marker range     | 0xFF8 – 0xFFF | 0xFFF8 – 0xFFFF  |
| Typical media        | Floppies      | Small hard disks |

## In short:

* FAT12 = ideal for tiny media (floppies, <16 MB).
* FAT16 = ideal for small disks (16 MB – 2 GB).
* Both formats rely on cluster count and cluster size limits for full Windows compatibility.