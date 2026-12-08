make_imports(){
 name=$1
 shift
 echo "LIBRARY $name.dll" > imports.def
 echo EXPORTS >> imports.def
 echo .text > imports.s
 for symbol in "$@"; do
  echo " $symbol" >> imports.def
  echo ".globl $symbol" >> imports.s
  echo "$symbol:" >> imports.s
  echo ret >> imports.s
 done
 python assemble.py imports.s imports.obj
 ld -mi386pep --dll --entry 0 --out-implib "$name.a" imports.obj imports.def -o "$name.dll"
}
