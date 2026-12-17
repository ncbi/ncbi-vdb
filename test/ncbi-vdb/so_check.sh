#!/bin/sh

K=$(nm $1 | grep " U " | grep -v GLIBC | grep -v " U xml " | grep -v @CXXABI_ | grep -v gnutls_);
if [ "$K" != "" ]
	then echo "Error: $1 contains unresolved external references:\n $K" && exit 1;
fi
