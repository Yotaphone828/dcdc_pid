#include "INA226.h"

void INA226_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOB, ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3 | GPIO_Pin_4;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    GPIO_SetBits(GPIOB, GPIO_Pin_3 | GPIO_Pin_4);
}

//delay
static void delay_nns(uint16_t D)  //30纳秒ns  根据手册要用到IIC的HS高速模式
{
    while(--D);
}

void delay_nms(uint16_t ms)  //毫秒
{
    uint16_t i;
    uint32_t M = 0;//720W
    for(i = 0;i < ms; i++)
    for(M=12000;M > 0;M--);
}

void delay_nus(uint16_t us)//微秒
{
    uint16_t i;
    uint16_t M = 0;//720W
    for(i = 0;i < us; i++)
    for(M=72;M > 0;M--);
}

//IIC


void INA226_IIC_Start(void)
{
    INA_SCL_SET;
    INA_SDA_SET;
    delay_nns(2);
     INA_SDA_RESET;//START:when CLK is high,DATA change form high to low 
    delay_nns(2);
    INA_SCL_RESET;;//钳住I2C总线，准备发送或接收数据 
    delay_nns(2);
}    

void INA226_IIC_Stop(void)
{
    INA_SDA_RESET;//STOP:when CLK is high DATA change form low to high
     delay_nns(2);
    INA_SCL_SET; 
     delay_nns(2);
    INA_SDA_SET;//发送I2C总线结束信号
    delay_nns(2);                                   
}

void INA226_IIC_Ack(void)
{
    INA_SDA_RESET;
    delay_nns(2);
    INA_SCL_SET;
    delay_nns(2);
    INA_SCL_RESET;;
    delay_nns(2);
    INA_SDA_SET;
}

void INA226_IIC_NAck(void)
{
    INA_SDA_SET;
    delay_nns(2);
    INA_SCL_SET;
delay_nns(2);
    INA_SCL_RESET;;
    delay_nns(2);
    INA_SDA_RESET;
}        

uint8_t INA226_IIC_Wait_Ack(void)
{
    uint8_t ucErrTime=0;
   
    INA_SDA_SET;
    delay_nns(2);       
    INA_SCL_SET;
    delay_nns(2);          
    
    while(READ_SDA)
    {
        ucErrTime++;
        if(ucErrTime>250)
        {
            INA226_IIC_Stop();
            return 1;
        }
    }
    INA_SCL_RESET;//时钟输出0        
    return 0;  
}

void INA226_IIC_Send_Byte(uint8_t txd)
{
   uint8_t i;
INA_SCL_RESET;;//拉低时钟开始数据传输
   for(i = 0;i < 8;i++)
    {              
        if(txd&0x80)
                    INA_SDA_SET;
                else
                    INA_SDA_RESET;                
        txd<<=1;       
                
        INA_SCL_SET;
        delay_nns(2);
        INA_SCL_RESET;
        delay_nns(2);
    }            
} 

uint8_t INA226_IIC_Read_Byte(unsigned char ack)
{
      uint8_t TData=0,i;
    for(i=0;i<8;i++)
    {
        INA_SCL_SET;
        delay_nns(2);
        TData=TData<<1;
            if(READ_SDA)
        {
            TData|=0x01;
        }
        INA_SCL_RESET;;
        delay_nns(2);
    }
        if(!ack)
            INA226_IIC_NAck();
        else
            INA226_IIC_Ack();
    return TData;
}

/**********************IIC_END*************************/

void INA226_Init(void)
{
    INA226_GPIO_Init();
    INA226_SendData(WRITE_ADDR,0x00,0x4727);//初始化结果采用64次平均值，全功能，连续模式
    INA226_SendData(WRITE_ADDR,0x05,0x800);//（当单位为mA时：0.002R=0xA00;0.01R=0x200）;(上限8A)0x800上限2A
}

void INA226_SendData(uint8_t addr,uint8_t reg,uint16_t data)
{
    uint8_t temp = 0;
    INA226_IIC_Start();
    INA226_IIC_Send_Byte(addr);
    INA226_IIC_Wait_Ack();
 
    INA226_IIC_Send_Byte(reg);
    INA226_IIC_Wait_Ack();
    
    temp = (uint8_t)(data>>8);
    INA226_IIC_Send_Byte(temp);
    INA226_IIC_Wait_Ack();
 
    temp = (uint8_t)(data&0x00FF);
    INA226_IIC_Send_Byte(temp);
    INA226_IIC_Wait_Ack();
    
    INA226_IIC_Stop();
}


void INA226_SetRegPointer(uint8_t addr,uint8_t reg)
{
    INA226_IIC_Start();
 
    INA226_IIC_Send_Byte(addr);
    INA226_IIC_Wait_Ack();
 
    INA226_IIC_Send_Byte(reg);
    INA226_IIC_Wait_Ack();
 
    INA226_IIC_Stop();
}


uint16_t INA226_ReadData(uint8_t addr)
{
    uint16_t temp=0;
    INA226_IIC_Start();
 
    INA226_IIC_Send_Byte(addr+1);
    INA226_IIC_Wait_Ack();
    
    temp = INA226_IIC_Read_Byte(1);
    temp<<=8;    
    temp |= INA226_IIC_Read_Byte(0);
    
    INA226_IIC_Stop();
    return temp;
}


uint16_t INA226_GetShuntCurrent(uint8_t addr)
{
    uint16_t temp=0;    
    INA226_SetRegPointer(addr,Current_Reg);
    temp = INA226_ReadData(addr);
//   if(temp&0x8000)    temp = ~(temp - 1);//保留符号留给读数函数处理
        return temp;
}
 
//获取 id
uint16_t  INA226_Get_ID(uint8_t addr)
{
    uint16_t temp=0;
    INA226_SetRegPointer(addr,ID_Reg);
    temp = INA226_ReadData(addr);
    return (uint16_t)temp;
}
 
//获取校准值
uint16_t INA226_GET_CAL_REG(uint8_t addr)
{    
    uint16_t temp=0;
    INA226_SetRegPointer(addr,Calib_Reg);
    temp = INA226_ReadData(addr);
    return temp;
}
 
//1.25mV/bit
uint16_t INA226_GetVoltage(uint8_t addr)
{
    uint16_t temp=0;
    INA226_SetRegPointer(addr,Bus_V_Reg);
    temp = INA226_ReadData(addr);
    return temp;    
}
 
 
 
//2.5uV/bit
uint16_t INA226_GetShuntVoltage(uint8_t addr)
{
	  uint16_t temp=0;
    INA226_SetRegPointer(addr,Shunt_V_Reg);
    temp = INA226_ReadData(addr);
    if(temp&0x8000)    temp = ~(temp - 1);    
    return temp;
}
 
//2.5mW/bit
uint16_t INA226_Get_Power(uint8_t addr)
{
    uint16_t temp=0;
    INA226_SetRegPointer(addr,Power_Reg);
    temp = INA226_ReadData(addr);
    return temp;
}


