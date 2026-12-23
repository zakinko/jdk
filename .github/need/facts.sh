# What the base system of this BSD does, where a patch rests on it.
uname -srm
ls -l /bin/true /usr/bin/true 2>&1
printf 'tier1_a = \\\n    x\nfoo = y\n' |
    sed -n -e 's/^#.*//g' -e 's/\([^ ]*\)\w*=.*/\1/gp'
echo "sed with \\w: rc=$?"
printf 'tier1_a = \\\n    x\nfoo = y\n' |
    sed -n -e 's/^#.*//g' -e 's/\([^ ]*\)[[:alnum:]_]*=.*/\1/gp'
echo "sed with [[:alnum:]_]: rc=$?"
