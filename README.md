### USRP JNA LIBRARY
JNA библиотека для взаимодействия с USRP B210
### WINDOWS
### Зависимости
#### 2. Visual Studio 2022 Build Tools
Visual Studio 2022 Build Tools (или полная VS) → компонент Desktop development with C++
В CLion указываем Toolchain = Visual Studio (MSVC x64)
#### 3. UHD Windows Installer
Переходим [сюда](https://files.ettus.com/binaries/uhd/latest_release/Windows10/), ищем билд, оканчивающися на VS2022, скачиваем, устанавливаем. \
Если пакет установлен по стандартому пути, проверить корректность установки можно через:
```
& "C:\Program Files\UHD\bin\uhd_find_devices.exe"
```
#### 4. vcpkg
vcpkg качаем через
```
git clone https://github.com/microsoft/vcpkg C:\tools\vcpkg
cd C:\tools\vcpkg
.\bootstrap-vcpkg.bat
```
При сборке нужно будет указывать
```
-DCMAKE_TOOLCHAIN_FILE=C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake
```
Эту опцию можно вписать в CLion в Settings → Build, Execution, Deployment → CMake → CMake options
#### 5. Boost + fftw3
Также для сборки c++ части нужны зависимости, они устанавливаются через
```
C:\tools\vcpkg install fftw3:x64-windows
C:\tools\vcpkg install boost:x64-windows
```
### Сборка
```
mkdir build
cd build
<CMAKE_EXE_PATH> .. -DCMAKE_TOOLCHAIN_FILE=C:/tools/vcpkg/scripts/buildsystems/vcpkg.cmake
<CMAKE_EXE_PATH> --build .
```

### LINUX
### Зависимости
```
sudo apt install -y build-essential cmake pkg-config
sudo apt install -y software-properties-common
sudo add-apt-repository ppa:ettusresearch/uhd
sudo apt-get update
sudo apt-get install -y libuhd-dev uhd-host
sudo uhd_images_downloader
sudo apt install -y libfftw3-dev
```

#### Тестирование правильной usrp
```
sudo -E env UHD_IMAGES_DIR=/usr/share/uhd/4.9.0/images uhd_fft -f 100e6 -s 2e6 -g 30
```

