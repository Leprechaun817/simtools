#!/usr/pkg/bin/perl
#
# Checker script - checks if a bunch of macro11 object files have
# undefined symbols left over.
#
# Uses the dumpobj tool to parse the object files.
#
use strict;
use warnings;
use File::Basename qw(basename dirname);
use File::Spec;
use FindBin qw($RealBin);
use IO::Handle ();

my (%definitions, %references);
my $dumpobj;

sub fail {
    print STDERR "checker.pl: ", @_, "\n";
    exit 1;
}

sub find_dumpobj {
    my $name = $^O eq 'MSWin32' ? 'dumpobj.exe' : 'dumpobj';
    my @dirs = ($RealBin);
    push @dirs, dirname($RealBin) if lc(basename($RealBin)) eq 'tools';
    my @path = File::Spec->path();
    # Win32 File::Spec prepends "." even when it is absent from PATH.
    shift @path if $^O eq 'MSWin32' && @path && $path[0] eq '.';
    for my $dir (@dirs, @path) {
        my $candidate = File::Spec->catfile($dir, $name);
        return File::Spec->rel2abs($candidate) if -f $candidate && -x _;
    }
    fail("cannot find $name for object input");
}

for my $file (@ARGV) {
    my $is_def = $file =~ /\.def\z/i;
    my $input;
    if ($is_def) {
        open $input, '<', $file or fail("cannot open $file: $!");
    } else {
        $dumpobj ||= find_dumpobj();
        # dumpobj treats a leading "-" as a switch. Keep the original name
        # for the report and pass an absolute path as one literal argument.
        open $input, '-|', $dumpobj, File::Spec->rel2abs($file)
            or fail("cannot start $dumpobj for $file: $!");
    }

    my $in_gsd = 0;
    while (my $line = <$input>) {
        if ($line =~ /^GSD:/) {
            $in_gsd = 1;
        } elsif ($line =~ /^ENDGSD/) {
            $in_gsd = 0;
        } elsif ($in_gsd && $line =~ /^\s*GLOBAL[ \t]+([A-Z0-9.\$]+)[ \t]*=[0-9]*[ \t]+(.*)/) {
            # dumpobj prints RAD50 names in a six-character field.
            my ($symbol, $flags) = ($1, $2);
            if ($flags =~ /\bDEF\b/) {
                $definitions{$symbol} = 1;
            } else {
                push @{$references{$symbol}}, $file;
            }
        }
    }
    fail("cannot read $file: $!") if $input->error();
    unless (close $input) {
        my $status = $?;
        if (!$is_def && $status > 0) {
            my $reason = ($status & 127) ? "signal " . ($status & 127) : "exit " . ($status >> 8);
            fail("dumpobj failed for $file ($reason)");
        }
        fail("cannot finish reading $file: $!");
    }
}

my @unresolved = sort grep { !$definitions{$_} } keys %references;
print "Symbols with no definition:\n";
for my $symbol (@unresolved) {
    print "$symbol: ", join(' ', @{$references{$symbol}}), "\n";
}
print "(none)\n" unless @unresolved;
close STDOUT or fail("cannot write report: $!");
exit 0;
