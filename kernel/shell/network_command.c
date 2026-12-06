#include "xa.h"
#include "xa_dhcp.h"
#include "xa_e1000.h"
#include "xa_dns.h"
#include "xa_http.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include "xa_rtl8139.h"
#include "xa_shell_cmd.h"

static char *skip_space(char *p){while(*p==' '||*p=='\t')++p;return p;}
static char *word_preserve(char **cursor){
    char *p=skip_space(*cursor);
    if(*p=='\0'){*cursor=p;return NULL;}
    char *e=p;
    while(*e!='\0'&&*e!=' '&&*e!='\t')++e;
    if(*e!='\0')*e++='\0';
    *cursor=skip_space(e);
    return p;
}
static char *word(char **cursor){
    char *p=skip_space(*cursor);
    if(*p=='\0'){*cursor=p;return NULL;}
    char *e=p;
    while(*e!='\0'&&*e!=' '&&*e!='\t')++e;
    if(*e!='\0')*e++='\0';
    *cursor=skip_space(e);
    /* Shell command words are case-insensitive, including subcommands.
       Lowercase only the isolated token; IPv4 literals and numeric tokens
       are unchanged, and DNS names are case-insensitive by specification. */
    for(char *q=p;*q!='\0';++q)
        if(*q>='A'&&*q<='Z')*q=(char)(*q-'A'+'a');
    return p;
}
static bool parse_u32(const char *s,uint32_t *out){if(s==NULL||out==NULL||*s<'0'||*s>'9')return false;uint32_t n=0u;for(size_t i=0;s[i]!='\0';++i){if(s[i]<'0'||s[i]>'9'||n>(UINT32_MAX-(uint32_t)(s[i]-'0'))/10u)return false;n=n*10u+(uint32_t)(s[i]-'0');}*out=n;return true;}
static bool parse_ipv4(char *text,uint8_t out[4]){
    if(text==NULL||out==NULL)return false;uint32_t part=0u;unsigned digits=0u;size_t octet=0u;
    for(size_t i=0;;++i){char c=text[i];if(c>='0'&&c<='9'){if(++digits>3u)return false;part=part*10u+(uint32_t)(c-'0');if(part>255u)return false;}
        else if(c=='.'||c=='\0'){if(digits==0u||octet>=4u)return false;out[octet++]=(uint8_t)part;part=0u;digits=0u;if(c=='\0')break;}
        else return false;}
    return octet==4u;
}
static void print_ipv4(const uint8_t ip[4]){for(size_t i=0;i<4u;++i){terminal_write_u64(ip[i]);if(i!=3u)terminal_putc('.');}}
static bool parse_cidr(char *text,uint8_t network[4],uint8_t mask[4],uint8_t *prefix){
    if(text==NULL)return false;char *slash=NULL;for(size_t i=0;text[i]!='\0';++i)if(text[i]=='/')slash=&text[i];if(slash==NULL)return false;*slash++='\0';uint32_t p;if(!parse_ipv4(text,network)||!parse_u32(slash,&p)||p>32u)return false;*prefix=(uint8_t)p;
    for(size_t i=0;i<4u;++i){unsigned remaining=p>i*8u?p-(unsigned)i*8u:0u;mask[i]=remaining>=8u?0xFFu:(remaining==0u?0u:(uint8_t)(0xFFu<<(8u-remaining)));network[i]&=mask[i];}return true;
}
static void route_add_command(char *arguments){
    char *cidr=word(&arguments),*gateway_text=word(&arguments),*name=word(&arguments);uint8_t destination[4],mask[4],gateway[4];uint8_t prefix=0u,index=0u;
    if(cidr==NULL||gateway_text==NULL||name==NULL||!parse_cidr(cidr,destination,mask,&prefix)||!parse_ipv4(gateway_text,gateway)||!xa_netif_get_by_name(name,&index,NULL)){terminal_write("USAGE: ROUTE ADD NETWORK/PREFIX GATEWAY INTERFACE\n");return;}
    xa_net_route_t route={{0u,0u,0u,0u},{0u,0u,0u,0u},{0u,0u,0u,0u},prefix,index,100u};
    for(size_t i=0;i<4u;++i){route.destination[i]=destination[i];route.netmask[i]=mask[i];route.gateway[i]=gateway[i];}
    terminal_write(xa_net_route_add(&route)?"ROUTE ADDED.\n":"ROUTE REJECTED: CHECK INTERFACE, MASK, AND GATEWAY.\n");
}
static void route_del_command(char *arguments){
    char *cidr=word(&arguments),*name=word(&arguments);uint8_t destination[4],mask[4],prefix=0u,index=0u;
    if(cidr==NULL||name==NULL||!parse_cidr(cidr,destination,mask,&prefix)||!xa_netif_get_by_name(name,&index,NULL)){terminal_write("USAGE: ROUTE DEL NETWORK/PREFIX INTERFACE\n");return;}
    terminal_write(xa_net_route_remove(destination,mask,index)?"ROUTE REMOVED.\n":"ROUTE NOT FOUND.\n");
}

bool xa_shell_network_command(const char *command,char *arguments){
    if(command==NULL||arguments==NULL)return false;
    if(command[0]=='d'&&command[1]=='o'&&command[2]=='w'&&command[3]=='n'&&command[4]=='l'&&command[5]=='o'&&command[6]=='a'&&command[7]=='d'&&command[8]=='\0'){
        char *url=word_preserve(&arguments),*name=word_preserve(&arguments);
        if(url==NULL||name==NULL||*arguments!='\0'){
            terminal_write("USAGE: DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME\n");
            return true;
        }
        (void)xa_http_download(url,name);
        return true;
    }
    if(command[0]=='h'&&command[1]=='t'&&command[2]=='t'&&command[3]=='p'&&command[4]=='\0'){
        char *sub=word(&arguments);
        if(sub==NULL||sub[0]!='g'||sub[1]!='e'||sub[2]!='t'||sub[3]!='\0'){
            terminal_write("USAGE: HTTP GET URL FILE.NAME\n");
            return true;
        }
        char *url=word_preserve(&arguments),*name=word_preserve(&arguments);
        if(url==NULL||name==NULL||*arguments!='\0'){
            terminal_write("USAGE: HTTP GET URL FILE.NAME\n");
            return true;
        }
        (void)xa_http_download(url,name);
        return true;
    }
    if(command[0]=='n'&&command[1]=='e'&&command[2]=='t'&&command[3]=='\0'){
        char *sub=word(&arguments);
        if(sub!=NULL&&sub[0]=='s'&&sub[1]=='t'&&sub[2]=='a'&&sub[3]=='r'&&sub[4]=='t'&&sub[5]=='\0'&&*arguments=='\0'){
            if(xa_net_start()){
                terminal_write("NETWORK DRIVER STARTED: ");
                terminal_write(xa_net_driver_name());
                terminal_write(" (POLLING MODE).\n");
                terminal_write(xa_net_driver_link_up() ? "LINK: UP\n" : "LINK: DOWN (CHECK VM NETWORK CONNECTION).\n");
            }
            else if(xa_net_driver_is_dma_quarantined())terminal_write("REFUSED: PREVIOUS DMA STOP WAS UNCERTAIN. REBOOT REQUIRED.\n");
            else {
                terminal_write("NETWORK START FAILED. E1000: ");
                terminal_write(xa_e1000_last_error());
                terminal_write("; RTL8139: device not found or initialization failed.\n");
            }
            return true;
        }
        if(sub!=NULL&&sub[0]=='s'&&sub[1]=='t'&&sub[2]=='o'&&sub[3]=='p'&&sub[4]=='\0'&&*arguments=='\0'){
            xa_net_stop();
            if(xa_net_driver_is_dma_quarantined())terminal_write("NETWORK STOPPED WITH DMA QUARANTINE. DO NOT RESTART; REBOOT REQUIRED.\n");
            else terminal_write("NETWORK DRIVER STOPPED; PCI BUS MASTERING DISABLED.\n");
            return true;
        }
        terminal_write("USAGE: NET START | NET STOP\n");return true;
    }
    if(command[0]=='i'&&command[1]=='f'&&command[2]=='c'&&command[3]=='o'&&command[4]=='n'&&command[5]=='f'&&command[6]=='i'&&command[7]=='g'&&command[8]=='\0'){
        char *name=word(&arguments),*action=word(&arguments);
        if(name==NULL || action==NULL){xa_net_show_interfaces();return true;}
        if(action[0]=='u'&&action[1]=='p'&&action[2]=='\0'){
            if(name[0]=='e'&&name[1]=='t'&&name[2]=='h'&&name[3]=='0'&&name[4]=='\0'){
                if(xa_net_start())terminal_write("ETH0 UP.\n");else terminal_write("ETH0 UNAVAILABLE. CHECK SUPPORTED PCI NIC AND DRIVER STATUS.\n");
            }else terminal_write("UNKNOWN INTERFACE.\n");return true;
        }
        if(action[0]=='d'&&action[1]=='o'&&action[2]=='w'&&action[3]=='n'&&action[4]=='\0'){
            if(name[0]=='e'&&name[1]=='t'&&name[2]=='h'&&name[3]=='0'&&name[4]=='\0'){
                xa_net_stop();
                if(xa_net_driver_is_dma_quarantined())terminal_write("ETH0 DOWN; DMA QUARANTINED. REBOOT REQUIRED.\n");
                else terminal_write("ETH0 DOWN; PCI BUS MASTERING DISABLED.\n");
            }else terminal_write("UNKNOWN INTERFACE.\n");return true;
        }
        if(action[0]=='i'&&action[1]=='n'&&action[2]=='e'&&action[3]=='t'&&action[4]=='\0'){
            char *ip_text=word(&arguments),*mask_key=word(&arguments),*mask_text=word(&arguments);
            char *gateway_key=word(&arguments),*gateway_text=word(&arguments);
            uint8_t index=0u,ip[4],mask[4],gateway[4]={0u,0u,0u,0u},network[4],prefix=0u;
            xa_netif_t previous; xa_net_route_t old_routes[XA_NET_ROUTE_MAX]; size_t old_count=0u;
            bool valid=ip_text!=NULL&&mask_key!=NULL&&mask_text!=NULL&&
                mask_key[0]=='n'&&mask_key[1]=='e'&&mask_key[2]=='t'&&mask_key[3]=='m'&&mask_key[4]=='a'&&mask_key[5]=='s'&&mask_key[6]=='k'&&mask_key[7]=='\0'&&
                parse_ipv4(ip_text,ip)&&parse_ipv4(mask_text,mask)&&xa_netif_get_by_name(name,&index,&previous);
            bool has_gateway=false;
            if(gateway_key!=NULL){
                has_gateway=gateway_key[0]=='g'&&gateway_key[1]=='a'&&gateway_key[2]=='t'&&gateway_key[3]=='e'&&gateway_key[4]=='w'&&gateway_key[5]=='a'&&gateway_key[6]=='y'&&gateway_key[7]=='\0'&&gateway_text!=NULL&&parse_ipv4(gateway_text,gateway);
                valid=valid&&has_gateway;
            }
            if(!valid){terminal_write("USAGE: IFCONFIG INTERFACE INET ADDRESS NETMASK MASK [GATEWAY ADDRESS]\n");return true;}
            bool zero_seen=false,mask_valid=true;
            for(size_t i=0;i<4u;++i)for(uint8_t bit=0x80u;bit!=0u;bit>>=1){bool set=(mask[i]&bit)!=0u;if(zero_seen&&set)mask_valid=false;if(!set)zero_seen=true;else ++prefix;}
            if(!mask_valid||prefix==0u||ip[0]==0u||ip[0]>=224u||ip[0]==127u){terminal_write("INVALID STATIC IPV4 CONFIGURATION.\n");return true;}
            for(size_t i=0;i<4u;++i)network[i]=(uint8_t)(ip[i]&mask[i]);
            if(previous.has_ipv4){for(size_t i=0;i<xa_net_route_count()&&old_count<XA_NET_ROUTE_MAX;++i){xa_net_route_t route;if(xa_net_route_get(i,&route)&&route.interface_index==index)old_routes[old_count++]=route;}}
            if(!xa_netif_set_ipv4(index,ip,mask,gateway)){terminal_write("IPV4 CONFIGURATION REJECTED.\n");return true;}
            xa_net_route_t connected={{0u,0u,0u,0u},{0u,0u,0u,0u},{0u,0u,0u,0u},prefix,index,100u};
            for(size_t i=0;i<4u;++i){connected.destination[i]=network[i];connected.netmask[i]=mask[i];}
            bool committed=xa_net_route_add(&connected);
            if(committed&&has_gateway){xa_net_route_t def={{0u,0u,0u,0u},{0u,0u,0u,0u},{0u,0u,0u,0u},0u,index,100u};for(size_t i=0;i<4u;++i)def.gateway[i]=gateway[i];committed=xa_net_route_add(&def);}
            if(!committed){
                (void)xa_netif_clear_ipv4(index);
                if(previous.has_ipv4){(void)xa_netif_set_ipv4(index,previous.ipv4,previous.netmask,previous.gateway);for(size_t i=0;i<old_count;++i)(void)xa_net_route_add(&old_routes[i]);}
                terminal_write("IPV4 CONFIGURATION FAILED; PREVIOUS STATE RESTORED.\n");return true;
            }
            terminal_write("STATIC IPV4 CONFIGURED: ");print_ipv4(ip);terminal_write("/ ");terminal_write_u64(prefix);terminal_newline();return true;
        }
        terminal_write("USAGE: IFCONFIG [INTERFACE] [UP|DOWN|INET ADDRESS NETMASK MASK [GATEWAY ADDRESS]]\n");return true;
    }
    if(command[0]=='i'&&command[1]=='p'&&command[2]=='\0'){
        char *sub=word(&arguments);if(sub!=NULL&&sub[0]=='a'&&sub[1]=='d'&&sub[2]=='d'&&sub[3]=='r'&&sub[4]=='\0'){xa_net_show_interfaces();return true;}terminal_write("USAGE: IP ADDR\n");return true;
    }
    if(command[0]=='r'&&command[1]=='o'&&command[2]=='u'&&command[3]=='t'&&command[4]=='e'&&command[5]=='\0'){
        char *sub=word(&arguments);if(sub==NULL|| (sub[0]=='s'&&sub[1]=='h'&&sub[2]=='o'&&sub[3]=='w'&&sub[4]=='\0')){xa_net_show_routes();return true;}
        if(sub[0]=='a'&&sub[1]=='d'&&sub[2]=='d'&&sub[3]=='\0'){route_add_command(arguments);return true;}
        if(sub[0]=='d'&&sub[1]=='e'&&sub[2]=='l'&&sub[3]=='\0'){route_del_command(arguments);return true;}
        terminal_write("USAGE: ROUTE [SHOW|ADD|DEL]\n");return true;
    }
    if(command[0]=='p'&&command[1]=='i'&&command[2]=='n'&&command[3]=='g'&&command[4]=='\0'){
        char *target=word(&arguments);uint8_t ip[4];uint32_t elapsed=0u;
        if(target==NULL||!parse_ipv4(target,ip)){terminal_write("USAGE: PING IPV4-ADDRESS\n");return true;}
        terminal_write("PING ");print_ipv4(ip);terminal_write(" ... ");
        if(xa_net_ping_ipv4(ip,1500u,&elapsed)){terminal_write("REPLY, TIME=");terminal_write_u64(elapsed);terminal_write(" MS\n");}else terminal_write("FAILED / TIMEOUT / NO ROUTE.\n");return true;
    }
    if(command[0]=='d'&&command[1]=='h'&&command[2]=='c'&&command[3]=='p'&&command[4]=='\0'){
        char *name=word(&arguments);if(name==NULL)name="eth0";uint8_t index=0u;
        if(!xa_netif_get_by_name(name,&index,NULL)){terminal_write("INTERFACE NOT FOUND. RUN NET START FIRST.\n");return true;}
        terminal_write("DHCP DISCOVER / REQUEST ... ");
        if(xa_dhcp_configure(index,1500u))terminal_write("LEASE CONFIGURED.\n");else terminal_write("FAILED / TIMEOUT / UNSUPPORTED INTERFACE.\n");return true;
    }
    if((command[0]=='d'&&command[1]=='n'&&command[2]=='s'&&command[3]=='\0')||
       (command[0]=='n'&&command[1]=='s'&&command[2]=='l'&&command[3]=='o'&&command[4]=='o'&&command[5]=='k'&&command[6]=='u'&&command[7]=='p'&&command[8]=='\0')){
        char *name=word(&arguments),*server_text=word(&arguments);uint8_t server[4],address[4];
        if(name==NULL){terminal_write("USAGE: DNS NAME [SERVER-IP]\n");return true;}
        if(server_text!=NULL){if(!parse_ipv4(server_text,server)){terminal_write("INVALID DNS SERVER ADDRESS.\n");return true;}}
        else if(!xa_dhcp_get_dns(server)){terminal_write("NO DNS SERVER. RUN DHCP OR PROVIDE SERVER-IP.\n");return true;}
        terminal_write("DNS ");terminal_write(name);terminal_write(" VIA ");print_ipv4(server);terminal_write(" ... ");
        if(xa_dns_lookup(name,server,address,2500u)){print_ipv4(address);terminal_newline();}else terminal_write("LOOKUP FAILED / TIMEOUT.\n");return true;
    }
    return false;
}
