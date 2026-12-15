{
  description = "hyproverview: workspace tape and window overview for Hyprland";

  inputs = {
    hyprland.url = "git+https://github.com/hyprwm/Hyprland?submodules=1";
    nixpkgs.follows = "hyprland/nixpkgs";
    systems.follows = "hyprland/systems";
  };

  outputs = {
    self,
    hyprland,
    nixpkgs,
    systems,
    ...
  }: let
    inherit (nixpkgs) lib;
    version = lib.strings.trim (builtins.readFile ./VERSION);
    eachSystem = lib.genAttrs (import systems);
    pkgsFor = eachSystem (system:
      import nixpkgs {
        localSystem.system = system;
        overlays = [hyprland.overlays.hyprland-packages];
      });
  in {
    packages = eachSystem (system: let
      pkgs = pkgsFor.${system};
      hyprlandPkg = hyprland.packages.${system}.hyprland;
    in {
      default = pkgs.hyprlandPlugins.mkHyprlandPlugin {
        pluginName = "hyproverview";
        inherit version;
        src = lib.fileset.toSource {
          root = ./.;
          fileset = lib.fileset.unions [./CMakeLists.txt ./VERSION ./src ./LICENSE ./licenses];
        };
        inherit (hyprlandPkg) nativeBuildInputs;
        buildInputs = hyprlandPkg.buildInputs ++ [pkgs.cairo pkgs.pango];
        meta = {
          description = "Workspace tape and window overview for Hyprland";
          license = lib.licenses.bsd3;
          platforms = lib.platforms.linux;
        };
      };
      hyproverview = self.packages.${system}.default;
    });

    checks = eachSystem (system: let
      pkgs = pkgsFor.${system};
      src = lib.fileset.toSource {
        root = ./.;
        fileset = lib.fileset.unions [./CMakeLists.txt ./VERSION ./src ./tests ./LICENSE ./licenses ./.clang-format ./.clang-tidy];
      };
    in {
      hyproverview = self.packages.${system}.default;
      unit-tests = pkgs.runCommand "hyproverview-unit-tests" {
        inherit src;
        nativeBuildInputs = [pkgs.cmake pkgs.gcc pkgs.pkg-config];
        buildInputs = [pkgs.libxkbcommon pkgs.cairo pkgs.pango];
      } ''
        cmake -S "$src" -B build -DBUILD_TESTING=ON
        cmake --build build -j2
        ctest --test-dir build --output-on-failure
        touch "$out"
      '';
    });
  };
}
