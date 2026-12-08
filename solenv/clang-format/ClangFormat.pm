# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

package ClangFormat;

use strict;
use warnings;

our @EXPORT_OK = qw(get_excludelist get_wanted_version get_own_directory get_extension_regex get_platform_arch find check_style);

# Reads the excludelist.
sub get_excludelist()
{
    my $src = "c|cpp|cxx|h|hxx|inl";
    my %excludelist_names = ();

    # Read the excludelist.
    if (open(LINES, "solenv/clang-format/excludelist"))
    {
        while (my $line = <LINES>)
        {
            chomp $line;
            $excludelist_names{$line} = 1;
        }
    }

    return \%excludelist_names;
}

# Returns the clang-format version used of style enforcement.
sub get_wanted_version()
{
    return "23.1.4";
}

# Returns the directory that can host a binary which is used automatically, even
# if it's not in PATH.
sub get_own_directory()
{
    return "/opt/lo/bin";
}

# Returns a regex matching filenames we clang-format.
sub get_extension_regex()
{
    return "c|cpp|cxx|h|hxx|inl";
}

# Use clang-format from CLANG_FORMAT, from our dedicated directory or from
# PATH, in this order.
sub find()
{
    my $version = get_wanted_version();
    my $opt_lo = get_own_directory();
    my $clang_format;
    if ($ENV{CLANG_FORMAT}) {
        $clang_format = $ENV{CLANG_FORMAT} if is_matching_clang_format_version($ENV{CLANG_FORMAT}, $version);
    } else {
        print "clang-format specified in CLANG_FORMAT environment variable does not match the required version $version\n" if $ENV{CLANG_FORMAT};
    }
    unless($clang_format)
    {
        my ($platform, $arch) = get_platform_arch();

        my @filecandidates = ("clang-format-$version-$platform-$arch", "clang-format-$version", "clang-format");
        unshift(@filecandidates, "clang-format-$version-$platform-$arch-static") if $platform eq "linux";
        unshift(@filecandidates, map { $_ . ".exe" } @filecandidates) if $platform eq "win";

        my @dirs = split /:/, $ENV{PATH};
        unshift(@dirs, $opt_lo);

        foreach my $dir (@dirs)
        {
            foreach my $file (map { "$dir/" . $_ } @filecandidates) {
                if (is_matching_clang_format_version($file, $version)) {
                    $clang_format = $file;
                    last;
                }
            }
            last if $clang_format;
        }
    }

    if ($^O eq "cygwin" && $clang_format)
    {
        $clang_format = `cygpath -m '$clang_format'`;
        chomp $clang_format;
    }

    return $clang_format;
}

# Diffs the original and the formatted version of a single file from the index.
sub check_style($$)
{
    # Make sure that not staged changes are not considered when diffing.
    my ($clang_format, $filename) = @_;
    my $index = $filename . ".index";
    system("git show :$filename > $index");
    my $format = $index . ".format";
    system("'$clang_format' -assume-filename=$filename $index > $format");
    my $ret = system("git --no-pager diff --no-index --exit-code $index $format") == 0;
    unlink($index);
    unlink($format);
    return $ret;
}

# platform & arch as used in the binaries provided
sub get_platform_arch()
{
    my $os = $^O;
    my $platform = "win"; # default to win so to not have to deal with msys/cygin/…
    $platform = "mac" if $os eq "darwin";
    $platform = "linux" if $os eq "linux";
    my $arch = `uname -m`; # on windows could still be x86_64 even on arm64 machines
    chomp $arch;
    $arch =~ s/arm64/aarch64/;
    $arch = "aarch64" if $os eq "win" && $ENV{"ProgramFiles(Arm)"}; # best guess

    return ($platform, $arch);
}

# Private functions.

# Is this binary the version we standardize on?
sub is_matching_clang_format_version($$)
{
    my ($clang_format, $version) = @_;
    if (! -x $clang_format)
    {
        return 0;
    }

    return `'$clang_format' -version` =~ /^clang-format version $version(-\d+)?( .*)?/;
}

1;

# vim: set shiftwidth=4 softtabstop=4 expandtab:
