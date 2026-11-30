// Run from the standalone Steam probe. All six endpoints are local to this process.
static bool exchange(Peer &sender, Peer &receiver, Type type, const void *payload, size_t bytes){
    if(!send_packet(sender,type,payload,bytes))return false;
    sockets->FlushMessagesOnConnection(sender.connection);
    auto deadline=GetTickCount64()+1500;
    do {
        SteamNetworkingMessage_t *msg=nullptr;
        int count=sockets->ReceiveMessagesOnConnection(receiver.connection,&msg,1);
        if(count<0)return false;
        if(count==1){
            drnet::Packet packet{};
            bool ok=drnet::decode(msg->m_pData,msg->m_cbSize,packet)&&packet.type==type
                &&packet.size==bytes&&!memcmp(packet.body,payload,bytes)&&receiver.session.accept(packet);
            if(ok&&type==Type::SeatUpdate){drnet::Seat seat{};ok=drnet::read_seat(packet.body,seat);}
            msg->Release();return ok;
        }
        sockets->RunCallbacks();Sleep(1);
    }while(GetTickCount64()<deadline);
    return false;
}
static bool test_local_party(){
    Peer host[3]{},guest[3]{};
    drnet::Seat roster[4]{};
    roster[0].id=self_id;
    bool ok=true;
    for(int i=0;i<3&&ok;i++){
        ok=sockets->CreateSocketPair(&host[i].connection,&guest[i].connection,false,nullptr,nullptr);
        if(!ok)break;
        uint8_t seed[16]{uint8_t(i+1)};
        host[i].session.begin(true,dr_content_fingerprint,seed);
        guest[i].session.begin(false,dr_content_fingerprint,seed);
        roster[i+1].id=76561198000000010ull+i; // Fixture label only.
        auto &pick=roster[i+1].character;snprintf(pick.name,sizeof(pick.name),"Buddy %d",i+2);
        ok=exchange(host[i],guest[i],Type::Challenge,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Hello,dr_content_fingerprint,32)
            &&exchange(host[i],guest[i],Type::Ready,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Pick,&pick,sizeof(pick));
    }
    for(int i=0;i<3&&ok;i++){
        for(unsigned slot=0;slot<4&&ok;slot++){
            uint8_t body[drnet::SeatBytes];drnet::write_seat(body,slot,roster[slot]);
            ok=exchange(host[i],guest[i],Type::SeatUpdate,body,sizeof(body));
        }
        uint8_t town=1,award[]={1,2},end=0;
        ok=ok&&exchange(host[i],guest[i],Type::Activity,&town,1)
            &&exchange(host[i],guest[i],Type::Award,award,2)
            &&exchange(host[i],guest[i],Type::Activity,&end,1);
    }
    for(int i=0;i<3;i++){
        if(host[i].connection)sockets->CloseConnection(host[i].connection,0,nullptr,false);
        if(guest[i].connection)sockets->CloseConnection(guest[i].connection,0,nullptr,false);
    }
    return ok;
}
