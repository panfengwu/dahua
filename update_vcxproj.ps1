$path = '.\大华.vcxproj'
$path = '.\大华.vcxproj'
$content = Get-Content $path -Raw

$old = @'
<AdditionalIncludeDirectories>$(ProjectDir)SDK\Include;$(ProjectDir)SDK\Include\Common;$(ProjectDir)SDK\DLL;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
'@
$new = @'
<AdditionalIncludeDirectories>C:\Qt\6.11.0\msvc2022_64\include;C:\Qt\6.11.0\msvc2022_64\include\QtCore;C:\Qt\6.11.0\msvc2022_64\include\QtGui;C:\Qt\6.11.0\msvc2022_64\include\QtWidgets;$(ProjectDir)SDK\Include;$(ProjectDir)SDK\DLL;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<ConformanceMode>true</ConformanceMode>
      <AdditionalIncludeDirectories>C:\Qt\6.11.0\msvc2022_64\include;C:\Qt\6.11.0\msvc2022_64\include\QtCore;C:\Qt\6.11.0\msvc2022_64\include\QtGui;C:\Qt\6.11.0\msvc2022_64\include\QtWidgets;$(ProjectDir)SDK\Include;$(ProjectDir)SDK\Include\Common;$(ProjectDir)SDK\DLL;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
'@
$new = @'
<ConformanceMode>true</ConformanceMode>
      <LanguageStandard>stdcpp17</LanguageStandard>
      <AdditionalOptions>/Zc:__cplusplus %(AdditionalOptions)</AdditionalOptions>
      <AdditionalIncludeDirectories>C:\Qt\6.11.0\msvc2022_64\include;C:\Qt\6.11.0\msvc2022_64\include\QtCore;C:\Qt\6.11.0\msvc2022_64\include\QtGui;C:\Qt\6.11.0\msvc2022_64\include\QtWidgets;$(ProjectDir)SDK\Include;$(ProjectDir)SDK\DLL;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<AdditionalLibraryDirectories>$(ProjectDir)SDK\Lib\Win64;$(ProjectDir)SDK\DLL;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>
'@
$new = @'
<AdditionalLibraryDirectories>C:\Qt\6.11.0\msvc2022_64\lib;$(ProjectDir)SDK\Lib\Win64;$(ProjectDir)SDK\DLL;$(ProjectDir)SDK\Demo\Mfc分类Demo\20.热成像\dhplay\win64;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<AdditionalDependencies>dhnetsdk.lib;play.lib;comctl32.lib;%(AdditionalDependencies)</AdditionalDependencies>
'@
$new = @'
<AdditionalDependencies>Qt6EntryPoint.lib;Qt6Widgets.lib;Qt6Gui.lib;Qt6Core.lib;dhnetsdk.lib;play.lib;comctl32.lib;%(AdditionalDependencies)</AdditionalDependencies>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<Command>xcopy /Y /D "$(ProjectDir)SDK\Bin\*.dll" "$(OutDir)"</Command>
'@
$new = @'
<Command>call &quot;$(ProjectDir)deploy_qt_runtime.cmd&quot; &quot;$(OutDir)&quot;</Command>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<Command>xcopy /Y /D "$(ProjectDir)SDK\Bin\*.dll" "$(OutDir)" &amp;&amp; "C:\Qt\6.11.0\msvc2022_64\bin\windeployqt.exe" --dir "$(OutDir)" "$(TargetPath)"</Command>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<ClCompile Include="main.cpp" />
'@
$new = @'
<ClCompile Include="main.cpp">
      <ExcludedFromBuild Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">true</ExcludedFromBuild>
      <ExcludedFromBuild Condition="'$(Configuration)|$(Platform)'=='Release|x64'">true</ExcludedFromBuild>
    </ClCompile>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

$old = @'
<ClCompile Include="ui.cpp" />
'@
$new = @'
<ClCompile Include="ui.cpp">
      <ExcludedFromBuild Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">true</ExcludedFromBuild>
      <ExcludedFromBuild Condition="'$(Configuration)|$(Platform)'=='Release|x64'">true</ExcludedFromBuild>
    </ClCompile>
'@
$content = $content.Replace($old.Trim(), $new.Trim())

Set-Content $path $content -Encoding UTF8
Write-Output 'updated'


