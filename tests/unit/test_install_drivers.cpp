#include "HelperCommands.h"
#include "HelperProtocol.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>
#include <vector>

using HelperCommands::DatabaseRefresh;
using HelperCommands::DriverFacts;
using HelperCommands::DriverRequest;
using HelperCommands::DriverStepKind;
using HelperCommands::parseArguments;
using HelperCommands::Verb;
using Args = std::vector< std::string >;

namespace
{

DriverRequest
request( Args install, Args remove = { }, Args enable = { } )
{
    DriverRequest r;
    r.install = std::move( install );
    r.remove = std::move( remove );
    r.enable = std::move( enable );
    return r;
}

DriverFacts
facts( std::set< std::string > installed, bool grub = false, DatabaseRefresh refresh = DatabaseRefresh::Normal )
{
    DriverFacts f;
    f.installedPackages = std::move( installed );
    f.grubConfigExists = grub;
    f.refresh = refresh;
    return f;
}

std::vector< Args >
argvs( const DriverRequest& r, const DriverFacts& f )
{
    std::vector< Args > out;
    for ( const auto& step : HelperCommands::driverSteps( r, f ) )
    {
        out.push_back( step.argv );
    }
    return out;
}

}  // namespace

TEST_CASE( "install-drivers parses repeated --install, --remove and --enable", "[helper][drivers]" )
{
    const auto parsed = parseArguments( { "install-drivers",
                                          "--remove",
                                          "nvidia-open",
                                          "--install",
                                          "nvidia-580xx-dkms",
                                          "--install",
                                          "nvidia-580xx-utils",
                                          "--remove",
                                          "nvidia-utils",
                                          "--enable",
                                          "vboxservice.service" } );
    REQUIRE( parsed.ok );
    CHECK( parsed.request.verb == Verb::InstallDrivers );
    CHECK( parsed.request.drivers.install == Args { "nvidia-580xx-dkms", "nvidia-580xx-utils" } );
    CHECK( parsed.request.drivers.remove == Args { "nvidia-open", "nvidia-utils" } );
    CHECK( parsed.request.drivers.enable == Args { "vboxservice.service" } );
}

TEST_CASE( "install-drivers deduplicates and allows a package to be removed and reinstalled", "[helper][drivers]" )
{
    const auto parsed = parseArguments( { "install-drivers",
                                          "--install",
                                          "mesa",
                                          "--install",
                                          "mesa",
                                          "--remove",
                                          "nvidia-prime",
                                          "--install",
                                          "nvidia-prime",
                                          "--remove",
                                          "nvidia-prime" } );
    REQUIRE( parsed.ok );
    CHECK( parsed.request.drivers.install == Args { "mesa", "nvidia-prime" } );
    CHECK( parsed.request.drivers.remove == Args { "nvidia-prime" } );
}

TEST_CASE( "install-drivers rejects anything outside the allowlists", "[helper][drivers]" )
{
    // Not a driver package, or a package with a version/repo prefix, or an option-like value.
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "linux" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "extra/mesa" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa>=1" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "--overwrite=*" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--remove", "glibc" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa " } ).ok );
    // Units: only the listed services, and a unit is not a package nor the other way round.
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--enable", "sshd.service" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--enable", "vboxservice" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "vboxservice.service" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--enable", "mesa" } ).ok );
}

TEST_CASE( "install-drivers rejects malformed argument lists", "[helper][drivers]" )
{
    CHECK_FALSE( parseArguments( { "install-drivers" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--enable", "vboxservice.service" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--remove" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install=mesa" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "mesa" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--", "mesa" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--", "--install", "mesa" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "mesa", "--country", "Germany" } ).ok );
    CHECK_FALSE( parseArguments( { "install-drivers", "--Install", "mesa" } ).ok );
}

TEST_CASE( "install-drivers switches an NVIDIA branch: remove the old one, then upgrade and install",
           "[helper][drivers]" )
{
    const auto r = request( { "nvidia-580xx-dkms", "nvidia-580xx-utils", "nvidia-580xx-settings", "linux-headers" },
                            { "nvidia-open", "nvidia-utils", "nvidia-settings" } );
    const auto f = facts( { "nvidia-open", "nvidia-utils", "nvidia-settings", "linux", "grub" }, true );

    const auto steps = HelperCommands::driverSteps( r, f );
    REQUIRE( steps.size() == 2 );
    CHECK( steps[ 0 ].kind == DriverStepKind::Remove );
    CHECK(
        steps[ 0 ].argv
        == Args { "/usr/bin/pacman", "-Rns", "--noconfirm", "--", "nvidia-open", "nvidia-utils", "nvidia-settings" } );
    CHECK( steps[ 1 ].kind == DriverStepKind::Install );
    CHECK( steps[ 1 ].argv
           == Args { "/usr/bin/pacman",
                     "-Syu",
                     "--needed",
                     "--noconfirm",
                     "--",
                     "nvidia-580xx-dkms",
                     "nvidia-580xx-utils",
                     "nvidia-580xx-settings",
                     "linux-headers" } );
}

TEST_CASE( "install-drivers uses -Syyu when the refresh is forced, never -Sy alone", "[helper][drivers]" )
{
    const auto steps = argvs( request( { "mesa" } ), facts( { }, false, DatabaseRefresh::Forced ) );
    REQUIRE( steps.size() == 1 );
    CHECK( steps[ 0 ] == Args { "/usr/bin/pacman", "-Syyu", "--needed", "--noconfirm", "--", "mesa" } );

    for ( const auto refresh : { DatabaseRefresh::Normal, DatabaseRefresh::Forced } )
    {
        for ( const auto& step : HelperCommands::driverSteps( request( { "mesa" } ), facts( { }, true, refresh ) ) )
        {
            for ( const auto& arg : step.argv )
            {
                CHECK( arg != "-Sy" );
                CHECK( arg != "-Syy" );
            }
        }
    }
}

TEST_CASE( "install-drivers only removes what is installed", "[helper][drivers]" )
{
    CHECK( argvs( request( { }, { "amd-ucode", "xf86-video-intel" } ), facts( { "xf86-video-intel" } ) )
           == std::vector< Args > { { "/usr/bin/pacman", "-Rns", "--noconfirm", "--", "xf86-video-intel" } } );
    // Nothing installed: nothing to run.
    CHECK( HelperCommands::driverSteps( request( { }, { "amd-ucode" } ), facts( { } ) ).empty() );
}

TEST_CASE( "install-drivers regenerates grub.cfg after a microcode swap", "[helper][drivers]" )
{
    const auto r = request( { "intel-ucode" }, { "amd-ucode" } );
    const auto withGrub = argvs( r, facts( { "amd-ucode" }, true ) );
    REQUIRE( withGrub.size() == 3 );
    CHECK( withGrub[ 0 ] == Args { "/usr/bin/pacman", "-Rns", "--noconfirm", "--", "amd-ucode" } );
    CHECK( withGrub[ 1 ] == Args { "/usr/bin/pacman", "-Syu", "--needed", "--noconfirm", "--", "intel-ucode" } );
    CHECK( withGrub[ 2 ] == Args { "/usr/bin/grub-mkconfig", "-o", "/boot/grub/grub.cfg" } );

    // No GRUB (systemd-boot, ...): no grub-mkconfig.
    CHECK( argvs( r, facts( { "amd-ucode" }, false ) ).size() == 2 );

    // Removing microcode alone (a VM) still needs it; so does a newly installed one.
    CHECK( argvs( request( { }, { "intel-ucode" } ), facts( { "intel-ucode" }, true ) ).back()
           == Args { "/usr/bin/grub-mkconfig", "-o", "/boot/grub/grub.cfg" } );
    CHECK( HelperCommands::changesMicrocode( request( { "amd-ucode" } ), facts( { } ) ) );

    // Already installed (--needed: no change) or not installed (nothing removed): no regeneration.
    CHECK_FALSE( HelperCommands::changesMicrocode( request( { "amd-ucode" } ), facts( { "amd-ucode" } ) ) );
    CHECK_FALSE( HelperCommands::changesMicrocode( request( { "mesa" }, { "intel-ucode" } ), facts( { } ) ) );
    CHECK( argvs( request( { "amd-ucode", "mesa" } ), facts( { "amd-ucode" }, true ) ).size() == 1 );
}

TEST_CASE( "install-drivers enables units last", "[helper][drivers]" )
{
    const auto steps = HelperCommands::driverSteps(
        request( { "open-vm-tools" }, { }, { "vmtoolsd.service", "vmware-vmblock-fuse.service" } ), facts( { } ) );
    REQUIRE( steps.size() == 2 );
    CHECK( steps[ 1 ].kind == DriverStepKind::EnableUnits );
    CHECK( steps[ 1 ].argv
           == Args { "/usr/bin/systemctl", "enable", "--", "vmtoolsd.service", "vmware-vmblock-fuse.service" } );
}

TEST_CASE( "pacman local database entries map to package names", "[helper][drivers]" )
{
    using HelperCommands::packageNameFromLocalDbEntry;
    CHECK( packageNameFromLocalDbEntry( "nvidia-open-620.85.02-3" ) == "nvidia-open" );
    CHECK( packageNameFromLocalDbEntry( "lib32-nvidia-580xx-utils-580.95.05-1" ) == "lib32-nvidia-580xx-utils" );
    CHECK( packageNameFromLocalDbEntry( "amd-ucode-20261110.abc-1" ) == "amd-ucode" );
    CHECK( packageNameFromLocalDbEntry( "mesa-1:25.3.1-1" ) == "mesa" );
    CHECK( packageNameFromLocalDbEntry( "ALPM_DB_VERSION" ).empty() );
    CHECK( packageNameFromLocalDbEntry( "a-b" ).empty() );
    CHECK( packageNameFromLocalDbEntry( "-1-2" ).empty() );
}

TEST_CASE( "systemd-boot entries that load a microcode image are found", "[helper][drivers]" )
{
    using HelperCommands::loaderEntryLoadsImage;
    const std::string entry = "title Arch Linux\nlinux /vmlinuz-linux\ninitrd  /amd-ucode.img\ninitrd "
                              "/initramfs-linux.img\noptions root=UUID=x rw\n";
    CHECK( loaderEntryLoadsImage( entry, "amd-ucode.img" ) );
    CHECK_FALSE( loaderEntryLoadsImage( entry, "intel-ucode.img" ) );
    CHECK( loaderEntryLoadsImage( "initrd /boot/intel-ucode.img /initramfs-linux.img\n", "intel-ucode.img" ) );
    CHECK_FALSE( loaderEntryLoadsImage( "# initrd /amd-ucode.img\n", "amd-ucode.img" ) );
    CHECK_FALSE( loaderEntryLoadsImage( "options amd-ucode.img\n", "amd-ucode.img" ) );
}
