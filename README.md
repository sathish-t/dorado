# Dorado

Dorado is a high-performance, easy-to-use, open source analysis engine for Oxford Nanopore reads.

Detailed information about Dorado and its features is available in the [Dorado Documentation](https://software-docs.nanoporetech.com/dorado/latest/).

## Features

* One executable with sensible defaults, automatic hardware detection and configuration.
* Runs on Apple silicon (M series) and Nvidia GPUs including multi-GPU with linear scaling (see [Platforms](#platforms)).
* [Modified basecalling](https://software-docs.nanoporetech.com/dorado/latest/basecaller/mods/).
* [Duplex basecalling](https://software-docs.nanoporetech.com/dorado/latest/basecaller/duplex/) (watch the following video for an introduction to [Duplex](https://youtu.be/8DVMG7FEBys)).
* Simplex [barcode classification](https://software-docs.nanoporetech.com/dorado/latest/barcoding/barcoding/).
* Support for aligned read output in SAM/BAM.
* Initial support for [poly(A) tail estimation](https://software-docs.nanoporetech.com/dorado/latest/basecaller/polya_estimation/).
* Support for [single-read error correction](https://software-docs.nanoporetech.com/dorado/latest/assembly/correct/).
* [POD5](https://github.com/nanoporetech/pod5-file-format) support for highest basecalling performance ([documentation](https://software-docs.nanoporetech.com/pod5/latest/)).
* Based on libtorch, the C++ API for pytorch.
* Multiple custom optimisations in CUDA and Metal for maximising inference performance.

If you encounter any problems building or running Dorado, please [report an issue](https://github.com/nanoporetech/dorado/issues).

## Installation

First, download the relevant installer for your platform:

 - [dorado-2.1.2-linux-x64](https://cdn.oxfordnanoportal.com/software/analysis/dorado-2.1.2-linux-x64.tar.gz)
 - [dorado-2.1.2-linux-arm64-cuda12 - Orin only](https://cdn.oxfordnanoportal.com/software/analysis/dorado-2.1.2-linux-arm64.tar.gz)
 - [dorado-2.1.2-linux-arm64-cuda13 - Jetson Thor / DGX Spark](https://cdn.oxfordnanoportal.com/software/analysis/dorado-2.1.2-linux-arm64-cuda-13.0.tar.gz)
 - [dorado-2.1.2-osx-arm64](https://cdn.oxfordnanoportal.com/software/analysis/dorado-2.1.2-osx-arm64.zip)
 - [dorado-2.1.2-win64](https://cdn.oxfordnanoportal.com/software/analysis/dorado-2.1.2-win64.zip)

Once the relevant `.tar.gz` or `.zip` archive is downloaded, extract the archive to your desired location.

You can then call Dorado using the full path, for example:

```bash
/path/to/dorado-x.y.z-linux-x64/bin/dorado basecaller hac pod5s/ > calls.bam
```

Or you can add the bin path to your `$PATH` environment variable, and run with the `dorado` command instead, for example:

```bash
dorado basecaller hac pod5s/ > calls.bam
```

Please visit the [dorado documentation](https://software-docs.nanoporetech.com/dorado/latest/) for more information on getting started.

See [DEV.md](DEV.md) for details about building Dorado for development.

## Platforms

Dorado is heavily-optimised for Nvidia A100 and H100 GPUs and will deliver maximal performance on systems with these GPUs.

Dorado has been tested extensively and supported on the following systems:

| Platform | GPU/CPU | Minimum Software Requirements |
| --- |---------|--------------|
| Linux x86_64  | (G)V100, A100, H100 | CUDA Driver ≥525.105 |
| Linux arm64 | Jetson Orin, Jetson Thor, DGX Spark* | Linux for Tegra ≥36.4.3 (JetPack ≥6.2) |
| Windows x86_64 | (G)V100, A100, H100 | CUDA Driver ≥529.19 |
| Apple | Apple Silicon (M series) | macOS ≥14 |

**DGX Spark supports all Dorado commands **except** Dorado `correct`. Support for Dorado `correct` will be added in a future release.*

Linux x64 or Windows systems not listed above but which have Nvidia GPUs with ≥8 GB VRAM and architecture from Pascal onwards (except P100/GP100) have not been widely tested but are expected to work. When basecalling with Apple devices, we recommend systems with ≥16 GB of unified memory.

If you encounter problems with running on your system, please [report an issue](https://github.com/nanoporetech/dorado/issues).

AWS Benchmarks on Nvidia GPUs for Dorado 0.3.0 are available [here](https://aws.amazon.com/blogs/hpc/benchmarking-the-oxford-nanopore-technologies-basecallers-on-aws/). Please note: Dorado's basecalling speed is continuously improving, so these benchmarks may not reflect performance with the latest release.

## Performance tips

1. Dorado will automatically detect your GPU's free memory and select an appropriate batch size.
2. Dorado will automatically run in multi-GPU `cuda:all` mode. If you have a heterogeneous collection of GPUs, select the faster GPUs using the `--device` flag (e.g., `--device cuda:0,2`). Not doing this will have a detrimental impact on performance.
3. On Windows systems with Nvidia GPUs, open Nvidia Control Panel, navigate into “Manage 3D settings” and then set “CUDA - Sysmem Fallback Policy” to “Prefer No Sysmem Fallback”.  This will provide a significant performance improvement.

## Running

The following are helpful commands for getting started with Dorado.
To see all options and their defaults, run `dorado -h` and `dorado <subcommand> -h`.

### Simplex basecalling

To run Dorado basecalling, using the automatically downloaded `hac` model on a directory of POD5 files or a single POD5 file.

```bash
dorado basecaller hac pod5s/ > calls.bam
```

To basecall a single file, simply replace the directory `pod5s/` with a path to your data file.

Click here for more details on [simplex basecalling](https://software-docs.nanoporetech.com/dorado/latest/basecaller/simplex/) including how to use the
`--resume-from` feature.

### Export current samples and base starts

Use `--emit-current PREFIX` to match each retained POD5 sample to a called base. This
example writes `run.samples.bin` and `run.reads.bin` in addition to `calls.bam`. A relative
prefix resolves against the current working directory, independent of `--output-dir`, and
parent directories are created if needed. You do not need `--emit-moves`.

```bash
dorado basecaller hac pod5s/ --emit-current run > calls.bam
```

Neither file may already exist, and Dorado checks this before it loads models. Dorado appends
samples as reads finish, then sorts the index in memory and writes it after basecalling. If two
retained reads have the same UUID, for example because the input includes two copies of a POD5
file, the export fails at this stage. If a read cannot be exported, Dorado logs an error
straight away and the export fails when basecalling finishes, so you can stop the run early.
**Wait for a successful exit before reading either file.** Dorado attempts to remove both files
it created if the export fails.

`--emit-current` does not support `--resume-from`, `--run-for` or `--run-batchsize-benchmarks break`.

#### Find a read in `PREFIX.reads.bin`

Both files are headerless and use little-endian numbers. The index contains one 76-byte record
per retained read, including a separate record for each split read. Byte positions below are
relative to the start of a record.

| Byte | Field | Type | Meaning |
|---:|---|---|---|
| 0 | `read_id` | `u128` | Output read UUID as an unsigned integer |
| 16 | `byte_offset` | `u64` | Start of this read in `PREFIX.samples.bin`, in bytes from the start of the file |
| 24 | `sample_count` | `u32` | Number of retained samples, excluding trimming and model padding |
| 28 | `sm` | `f32` | Dorado shift in picoamps |
| 32 | `sd` | `f32` | Dorado scale in picoamps |
| 36 | `calibration_offset` | `f32` | POD5 offset in raw counts |
| 40 | `calibration_scale` | `f32` | POD5 scale in picoamps per count |
| 44 | `sv` | 8 bytes | Scaling method (`pa`, `quantile` or `med_mad`) in ASCII. Shorter names are padded with zero bytes |
| 52 | `pod5_sample_offset` | `u64` | Index in the parent POD5 read's signal of this record's first exported sample (`split_point + num_trimmed_samples`, or SAM `sp + ts`) |
| 60 | `pod5_read_id` | `u128` | Parent POD5 read UUID as an unsigned integer. Equals `read_id` when the read was not split |

`quantile` fills all 8 bytes of `sv`, so the field has no terminating zero byte. Read exactly
8 bytes and strip trailing zeros instead of treating it as a C string.

To look up a UUID, remove its hyphens and interpret the hexadecimal digits as an integer.
Binary search the records at offsets `76 * i` in ascending **numeric** order. Comparing the
16 stored bytes as strings gives the wrong order. In Python, compare `uuid.UUID(text).int`
with `int.from_bytes(record[:16], "little")`.

To locate a read's exported samples back in its source POD5 file, read `pod5_read_id` as
`uuid.UUID(int=int.from_bytes(record[60:76], "little"))`, read `pod5_sample_offset` from
`record[52:60]`, and slice that POD5 read's signal as
`signal[pod5_sample_offset : pod5_sample_offset + sample_count]`. This works for split reads
without needing the BAM `pi` or `sp` tags.

#### Decode a read from `PREFIX.samples.bin`

Seek to `byte_offset` and read the following two arrays, where `N` is `sample_count`:

1. `N` signed 16-bit raw counts from the instrument's analogue-to-digital converter (ADC).
   Convert each count to picoamps with `(count + calibration_offset) * calibration_scale`.
2. `N` three-bit codes packed into `(3 * N + 7) // 8` bytes. Code `i` starts at bit `3 * i`,
   counting from the least significant bit of the first byte. Unused high bits are zero.

The arrays follow acquisition order. Use `sample_count` to stop at the read boundary.
The next index entry may point to an earlier block in the samples file.

Bits 0 and 1 encode A = 0, C = 1, G = 2 and T/U = 3. Bit 2 marks the start of a base,
including the first base and repeats. For example, `7 3 3 7 3` represents two consecutive Ts.
Starts follow the model's move table, so a model with a stride of six can mark a start only
every six samples. Samples before the first move carry the first base without a start bit.
Any incomplete final stride carries the last base.

For example, given the packed bytes for one read, this Python code recovers its base starts
as zero-based sample positions and bases. For RNA, reverse the resulting base sequence to
recover the original basecall. Keep the sample positions in acquisition order.

Dorado exports samples before alignment. With `--reference`, a reverse-strand SAM or BAM
record can contain the reverse complement of the original basecall. Supplementary records
can also omit hard-clipped bases. The current table still contains the full retained read.

```python
def base_starts(packed, sample_count):
    for i in range(sample_count):
        byte, bit = divmod(3 * i, 8)
        # A code can span two bytes. The final slice may contain just one.
        window = int.from_bytes(packed[byte:byte + 2], "little")
        code = (window >> bit) & 7
        if code & 4:
            yield i, "ACGT"[code & 3]
```

### DNA adapter and primer trimming

Dorado can detect and remove any adapter and/or primer sequences from the beginning and end of DNA reads. Note that if you intend to demultiplex the reads at some later time, trimming primers will likely result in some portions of the flanking regions of the barcodes being removed, which could prevent demultiplexing from working properly. For details see the dorado documentation on [read trimming](https://software-docs.nanoporetech.com/dorado/latest/basecaller/read_trimming/).

### Modified basecalling

Beyond the traditional A, T, C, and G basecalling, Dorado can also detect modified bases such as 5-methylcytosine (5mC), 5-hydroxymethylcytosine (5hmC), and N<sup>6</sup>-methyladenosine (6mA). These modified bases play crucial roles in epigenetic regulation.

For full details please read the documentation on [modified basecalling](https://software-docs.nanoporetech.com/dorado/latest/basecaller/mods/#introduction).

To call modifications, extend the [models argument](https://software-docs.nanoporetech.com/dorado/latest/models/selection/) with a comma-separated list of modifications:

```
dorado basecaller hac,5mCG_5hmCG,6mA pod5s/ > calls.bam
```

In the example above, basecalling is performed with the detection of both 5mC/5hmC in CG contexts and 6mA in all contexts. See here for details on [modified basecalling context](https://software-docs.nanoporetech.com/dorado/latest/basecaller/mods/#modification-context).

Refer to the [models list](https://software-docs.nanoporetech.com/dorado/latest/models/list/) table's _Compatible Modifications_ column to see available modifications.

Modified basecalling is also supported with [Duplex basecalling](https://software-docs.nanoporetech.com/dorado/latest/basecaller/duplex/#hemi-methylation-duplex-basecalling), where it produces hemi-methylation calls.

### Duplex

To run Duplex basecalling, run the command:

```
dorado duplex sup pod5s/ > duplex.bam
```

For more details please head to the [Dorado `duplex` basecalling documentation](https://software-docs.nanoporetech.com/dorado/latest/basecaller/duplex/).

### Alignment

Dorado supports aligning existing basecalls or producing aligned output directly, internally using [minimap2](https://github.com/lh3/minimap2).

To align existing basecalls, run:

```bash
dorado aligner <index> <reads>  > aligned.bam
```

where `index` is a reference to align to in (FASTQ/FASTA/.mmi) format and `reads` is a folder or file in any HTS format.

To basecall with alignment with duplex or simplex, run with the `--reference` option:

```bash
dorado basecaller <model> <reads> --reference <index> > calls.bam
```

For more details please check out the [Dorado `aligner` documentation](https://software-docs.nanoporetech.com/dorado/latest/basecaller/alignment/).

### Sequencing Summary

The Dorado `summary` command outputs a tab-separated file with read level sequencing information from the BAM file generated during basecalling. To create a summary, run:

```bash
dorado summary <bam> > summary.tsv
```

### Barcode Classification

Dorado supports barcode classification for existing basecalls as well as producing classified basecalls directly. Further details can be found at the [Dorado `barcoding` documentation](https://software-docs.nanoporetech.com/dorado/latest/barcoding/barcoding/).

### Poly(A) tail estimation

Dorado has initial support for estimating poly(A) tail lengths for cDNA (PCS and PCB kits) and RNA, and can be configured for use with custom primer sequences, interrupted tails, and plasmids. Note that Oxford Nanopore cDNA reads are sequenced in two different orientations and Dorado poly(A) tail length estimation handles both (A and T homopolymers). This feature can be enabled by passing `--estimate-poly-a` to the `basecaller` command. For more details check out the [dorado poly(A) estimation documentation](https://software-docs.nanoporetech.com/dorado/latest/basecaller/polya_estimation/).

### Read Error Correction

Dorado supports single-read error correction with the integration of the [HERRO](https://github.com/lbcb-sci/herro) algorithm. HERRO uses all-vs-all alignment followed by haplotype-aware correction using a deep learning model to achieve higher single-read accuracies. The corrected reads are primarily useful for generating _de novo_ assemblies of diploid organisms.

Dorado `correct` is available on all supported platforms *except* DGX Spark. Support for Dorado `correct` on DGX Spark will be added in a future release.

To correct reads, run:

```bash
dorado correct reads.fastq > corrected_reads.fasta
```

Checkout the [Dorado `correct` documentation](https://software-docs.nanoporetech.com/dorado/latest/assembly/correct/) for all the details.

### Polishing

Dorado `polish` is a high accuracy assembly polishing tool which outperforms similar tools for most ONT-based assemblies.

It takes as input a draft assembly produced by a tool such as [Hifiasm](https://github.com/chhylp123/hifiasm) or [Flye](https://github.com/mikolmogorov/Flye) and aligned reads and outputs an updated version of the assembly.

Additionally, Dorado `polish` can output a VCF file containing records for all variants discovered during polishing, or a gVCF file containing records for all locations in the input draft sequences.

Note that Dorado `polish` is a **haploid** polishing tool and does _not_ implement any sort of phasing internally. It will take input alignment data _as is_ and run it through the polishing model to produce the consensus sequences. For more information, please take a look at [this section](https://software-docs.nanoporetech.com/dorado/latest/assembly/polish/#polishing-diploidpolyploid-assemblies) of Dorado Docs.

For more information on how to get started, head to the [Dorado `polish` documentation](https://software-docs.nanoporetech.com/dorado/latest/assembly/polish/).

## Available basecalling models

Click here for a list of [all available Dorado models](https://software-docs.nanoporetech.com/dorado/latest/models/list/).

Dorado can often download [models automatically](https://software-docs.nanoporetech.com/dorado/latest/models/selection/#automatic-model-download) based on the [model argument](https://software-docs.nanoporetech.com/dorado/latest/models/selection/) used.

To download all models instead of using the automatic download, run:

```bash
dorado download --model all
```

Click here for more information on [Dorado `download`](https://software-docs.nanoporetech.com/dorado/latest/models/downloader/) and [Dorado model selection](https://software-docs.nanoporetech.com/dorado/latest/models/selection/).

## Troubleshooting Guide

Click here for the [Dorado troubleshooting documentation](https://software-docs.nanoporetech.com/dorado/latest/troubleshooting/troubleshooting/).

## Licence and Copyright

(c) 2025 Oxford Nanopore Technologies PLC.

Dorado is distributed under the terms of the Oxford Nanopore Technologies PLC.  Public License, v. 1.0.  If a copy of the License was not distributed with this file, You can obtain one at https://nanoporetech.com
