# PsiphonOverXray RPM spec (built by scripts/build-deploy.sh --rpm, which
# stages the usr/ tree and passes _rootfs/_version defines).
%define _rootfs %{getenv:POX_STAGE}/
%define _version %{getenv:POX_VERSION}

Name:           psiphonoverxray
Version:        %{_version}
Release:        1%{?dist}
Summary:        Route traffic through Xray or sing-box, optionally chained through Psiphon
License:        LicenseRef-Unspecified
URL:            https://github.com/
BuildArch:      %{_target_arch}

%description
Desktop app that routes system traffic through Xray or sing-box,
optionally chained through a Psiphon tunnel for the chosen exit region.

%install
cp -a %{_rootfs}/. %{buildroot}/

%files
/usr/bin/psiphonoverxray
/usr/lib/psiphonoverxray/
/usr/share/applications/psiphonoverxray.desktop
/usr/share/icons/hicolor/128x128/apps/psiphonoverxray.png
/usr/share/icons/hicolor/256x256/apps/psiphonoverxray.png
/usr/share/icons/hicolor/512x512/apps/psiphonoverxray.png

%changelog
* %{lua:print(os.date("!%a %b %d %Y"))} PsiphonOverXray developers - %{_version}
- Initial RPM packaging via scripts/build-deploy.sh --rpm
