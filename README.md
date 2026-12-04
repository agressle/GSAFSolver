# GSAFSolver

A solver for abstract argumentation frameworks with collective attacks (SETAFs) capable of providing RUP-style inconsistency proofs for unsatisfiable instances.

## Installation

Requires fmt (cf. https://fmt.dev). Build using CMake.

## Usage

Usage: solver [OPTIONS] -i `<FILE>`

Options:
  * -i `<FILE>`\
     A file that contains the encoding of the instance, see also: [instance file format](#instance-file-format).
  * -c `<FILE>`\
     A file to which the inconsistency proof is written, if the instance has no extension.
  * -d `<FILE>`\
     A file that contains the instance description, which can be used to map argument numbers to names, see also: [description file format](#description-file-format).
  * -g `<RATE>`\
     The factor by which the forget threshold grows per forget cycle. [default: 1.0]
  * -h `<HEURISTIC>`\
     The heuristic to use. [possible values: None, MaxOutDegree, MinInDegree, `PathLength<n>` or `PathLengthModified<n>` with n > 0, default: PathLength3]
  * -n `<EXTENSIONS>`\
     The number of extensions that should be enumerated or 0 for no limit. [default: 0]
  * -p `<FRACTION>`\
     The fraction of the learned clauses that are forgotten per forget cycle, from 0 to 1. [default: 0.5]
  * -a `<INCREMENT>`\
     The increase in the forget threshold per forget cycle as a multiple of the number of arguments. [default: 2.0]
  * -q\
     When provided, the extensions are not printed.
  * -r `<FILE>`\
     A file that contains the required arguments, see also: [required arguments file format](#required-arguments-file-format).
  * -s `<SEMANTICS>`\
     The semantics to use. [possible values: Stable (default), Admissible]
  * -t `<TIMEOUT>`\
     The timeout in seconds.

## Instance file format

The format is similar to the DIMACS format used by SAT solvers, where the header line gives the number of arguments and attacks and each subsequent line represents an attack, with the attacked argument named first and the arguments in the support trailing.

### Example
```
6 8 0
2 1 0
3 1 0
1 2 0
1 3 0
4 2 3 0
5 4 0
6 5 0
4 6 0
```
The first line of the instance encoding denotes that the framework consists of 6 arguments and 8 attacks. Every following line encodes an attack, with the second line encoding an attack from argument 1 to argument 2 and the sixth line encoding a "proper" set attack from arguments 2 and 3 to 4. 

## Description file format

Can be used to map the argument number to names, which will be reflected in the found models and can be referenced in the required arguments file. Argument names that are not unique cannot be referenced in the required arguments file.

### Example
```
1 Arg1
2 Arg2
3 Arg3
4 Arg4
```
Assigns the name "Arg1" to argument number 1.

## Required arguments file format

Can be used to instruct the solver to include or exclude some arguments without further justification.

### Example

```
1
-2
s Arg3
s -Arg4
```
Requires arguments with numbers 1 and 2 to be included / excluded respectively. Likewise for the arguments with names "Arg3" and "Arg4".