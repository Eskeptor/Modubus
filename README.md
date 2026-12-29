# ModuBus (모두버스) Alpha version
C++20 기반 Modbus RTU/TCP 클라이언트 정적 라이브러리입니다.
- Visual Studio 2026, MSVC v145

## 지원 기능
- Modbus RTU
  - CRC-16/Modbus
  - 브로드캐스트 쓰기
  - Win32 Serial API transport
- Modbus TCP
  - MBAP 인코딩/디코딩
  - TCP 분할 응답 처리
  - Transaction ID 검증
  - Winsock2 transport
- Function code `0x01`, `0x02`, `0x03`, `0x04`, `0x05`, `0x06`, `0x0F`, `0x10`
- 동기식 `CResult<T, CModbusError>` API
- 선택적 읽기 요청 재시도
- 쓰기 요청 기본 재시도 금지
- 클라이언트 모드 지원
※ 하나의 `CModbusClient` 인스턴스는 동시에 한 스레드에서만 사용해야 함

## 타임아웃과 재시도
- 연결, 쓰기, 읽기 타임아웃을 각각 설정할 수 있습니다.
- 읽기 재시도는 `SetReadRetries()`로 명시적으로 활성화합니다.
- timeout, transport, connection 오류만 읽기 재시도 대상으로 취급합니다.
- 쓰기 요청은 중복 적용 위험 때문에 재시도하지 않습니다.
- 재시도 전에 어댑터 연결을 초기화합니다.

## Visual Studio에서 빌드
1. `ModuBus.sln`을 Visual Studio 2026에서 엽니다.
2. 구성에서 `Debug` 또는 `Release`, 플랫폼에서 `x64`를 선택합니다.
3. 솔루션을 빌드합니다.

## 테스트
Visual Studio Test Explorer에서 다음 프로젝트를 실행할 수 있습니다.
- `ModuBus.UnitTests`
- `ModuBus.IntegrationTests`
※ `ModuBus.IntegrationTests`는 로컬 loopback Winsock 서버를 사용하므로 실제 Modbus 장치가 필요하지 않습니다.

## Modbus TCP 사용 예

```cpp
#include <memory>

#include "modubus/ModbusClient.hpp"
#include "modubus/adapters/TcpAdapter.hpp"
#include "modubus/transport/WinsockTransport.hpp"

using namespace modubus;

std::unique_ptr<CWinsockTransport> pTransport =
    std::make_unique<CWinsockTransport>("127.0.0.1", 502);
std::unique_ptr<CTcpAdapter> pAdapter =
    std::make_unique<CTcpAdapter>(std::move(pTransport));
CModbusClient client(std::move(pAdapter), 1);

client.SetTimeouts({
    std::chrono::milliseconds{3000},
    std::chrono::milliseconds{1000},
    std::chrono::milliseconds{1000}
});

CResult<void, CModbusError> cConnected = client.Connect();
if (cConnected)
{
    CResult<std::vector<std::uint16_t>, CModbusError> cRegisters =
        client.ReadHoldingRegisters(100, 4);
    if (cRegisters)
    {
        for (const std::uint16_t W_VALUE : cRegisters.GetValue())
        {
            // 읽은 register 처리
        }
    }
}
```

## Modbus RTU 사용 예

```cpp
#include <memory>

#include "modubus/ModbusClient.hpp"
#include "modubus/adapters/RtuAdapter.hpp"
#include "modubus/transport/WindowsSerialTransport.hpp"

using namespace modubus;

SSerialOptions stSerial;
stSerial.PortName = "COM3";
stSerial.BaudRate = 9600;

std::unique_ptr<CWindowsSerialTransport> pTransport =
    std::make_unique<CWindowsSerialTransport>(stSerial);
std::unique_ptr<CRtuAdapter> pAdapter =
    std::make_unique<CRtuAdapter>(std::move(pTransport));
CModbusClient client(std::move(pAdapter), 1);

CResult<void, CModbusError> cConnected = client.Connect();
if (cConnected)
{
    CResult<std::vector<bool>, CModbusError> cCoils = client.ReadCoils(0, 8);
    if (!cCoils)
    {
        const eModbusErrorCategory E_CATEGORY = cCoils.GetError().GetCategory();
        // 오류 범주에 따른 처리
    }
}
```


